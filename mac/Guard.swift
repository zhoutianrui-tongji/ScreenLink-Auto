import Foundation
import Darwin

// Only the ScreenLink sender reads these observations. No proxy or route writes.
struct DirectGuard {
 static let cli="/Applications/Tailscale.app/Contents/MacOS/Tailscale"
 static func run(_ exe:String,_ args:[String])->Data? {
  let p=Process(),pipe=Pipe()
  p.executableURL=URL(fileURLWithPath:exe);p.arguments=args
  p.environment=["PATH":"/usr/bin:/bin:/sbin:/usr/sbin","TAILSCALE_BE_CLI":"1","HOME":NSHomeDirectory()]
  p.standardOutput=pipe;p.standardError=FileHandle.nullDevice
  do{try p.run()}catch{return nil}
  DispatchQueue.global().asyncAfter(deadline:.now()+1.7){if p.isRunning{p.terminate()}}
  let d=pipe.fileHandleForReading.readDataToEndOfFile()
  p.waitUntilExit()
  return p.terminationStatus==0 ? d:nil
 }
 static func text(_ path:String,_ args:[String])->String{
  String(data:run(path,args) ?? Data(),encoding:.utf8) ?? ""
 }
 static func iface(_ ip:String)->String {
  text("/sbin/route",["-n","get",ip]).split(separator:"\n").first(where:{$0.contains("interface:")})?.split(separator:" ").last.map(String.init) ?? ""
 }
 static func clean(_ data:Data,peer:String,endpoint:String)->Bool{
  guard let obj=try? JSONSerialization.jsonObject(with:data) as? [String:Any],
        let rows=obj["connections"] as? [[String:Any]] else{return false}
  for row in rows{
   guard let m=row["metadata"] as? [String:Any] else{return false}
   let process="\(m["process"] ?? "") \(m["processPath"] ?? "")".lowercased()
   if process.contains("screenlink")||process.contains("tailscale"){return false}
   for name in ["destinationIP","remoteDestination","host","sniffHost"]{
    if let v=m[name] as? String,[peer,endpoint].contains(v.replacingOccurrences(of:"::ffff:",with:"")){return false}
   }
   if String(describing:m["destinationPort"] ?? "")=="48726"{return false}
  }
  return true
 }
 static func counters(_ report:String)->[String:UInt64]{
  var owner="",rows=[String:UInt64]()
  for line in report.split(separator:"\n"){
   let f=line.split(separator:",",omittingEmptySubsequences:false)
   guard f.count>=4 else{continue}
   if !f[0].hasPrefix("udp"){
    owner=f[0].hasPrefix("io.tailscale.ip.") ? String(f[0]):""
   }else if !owner.isEmpty && f[0].hasPrefix("udp4 "),let bytes=UInt64(f[3]){
    rows[owner+"|"+f[0]+"|"+f[1]]=bytes
   }
  }
  return rows
 }
 static func snapshot()->[String:UInt64]{
  counters(text("/usr/bin/nettop",["-n","-m","udp","-L","1","-x","-J","interface,bytes_in,bytes_out"]))
 }
 static func physical(_ a:[String:UInt64],_ b:[String:UInt64])->String?{
  guard a.keys==b.keys else{return nil}
  var devices=Set<String>()
  for (socket,bytes) in b{
   guard let old=a[socket],bytes>=old else{return nil}
   if bytes>old{devices.insert(String(socket.split(separator:"|",omittingEmptySubsequences:false).last ?? ""))}
  }
  guard devices.count==1,let nic=devices.first,nic.range(of:"^en[0-9]+$",options:.regularExpression) != nil else{return nil}
  return nic
 }
 static func check(local:String,peer:String,id:String)->String?{
  guard let d=run(cli,["status","--json"]),let obj=try? JSONSerialization.jsonObject(with:d) as? [String:Any],
   obj["BackendState"] as? String=="Running",(obj["TailscaleIPs"] as? [String])?.contains(local)==true,
   let nodes=obj["Peer"] as? [String:[String:Any]],let node=nodes.values.first(where:{$0["ID"] as? String==id}),
   (node["TailscaleIPs"] as? [String])?.contains(peer)==true,node["Online"] as? Bool==true,
   (node["PeerRelay"] as? String ?? "").isEmpty,node["ExitNode"] as? Bool != true,
   let addr=node["CurAddr"] as? String,let endpoint=addr.split(separator:":").first.map(String.init),
   inet_addr(endpoint) != INADDR_NONE,addr.split(separator:":").count==2 else{return "未确认设备直连"}
  guard iface(peer).hasPrefix("utun") else{return "隧道路由异常"}
  let before=snapshot()
  let ping=text(cli,["ping","--c","1","--timeout","800ms",peer])
  guard ping.contains(" via "+addr+" in "),!ping.contains("DERP") else{return "直连探测失败或经过中继"}
  var after=snapshot()
  if before==after && !before.isEmpty{usleep(60000);after=snapshot()}
  guard let nic=physical(before,after),
    text("/sbin/route",["-n","get","-ifscope",nic,endpoint]).contains("interface: "+nic+"\n")
   else{return "未确认 Tailscale 实际走物理网卡"}
  let socket="/var/run/clash-verge-service/users/\(getuid())/verge-mihomo.sock"
  guard let audit=run("/usr/bin/curl",["-q","-fsS","--max-time","0.45","--noproxy","*","--unix-socket",socket,"http://localhost/connections"]),
   clean(audit,peer:peer,endpoint:endpoint) else{return "Clash 命中或审计不可用"}
  return nil
 }
}
final class Permit {
 private let lock=NSLock()
 private var until:UInt64=0,stopped=false
 var valid:Bool{lock.lock();defer{lock.unlock()};return !stopped && DispatchTime.now().uptimeNanoseconds<until}
 func renew(_ start:UInt64){lock.lock();until=start+1_800_000_000;lock.unlock()}
 func stop(){lock.lock();stopped=true;lock.unlock()}
}
