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
 static func check(local:String,peer:String,id:String)->String?{
  guard let d=run(cli,["status","--json"]),let obj=try? JSONSerialization.jsonObject(with:d) as? [String:Any],
   obj["BackendState"] as? String=="Running",(obj["TailscaleIPs"] as? [String])?.contains(local)==true,
   let nodes=obj["Peer"] as? [String:[String:Any]],let node=nodes.values.first(where:{$0["ID"] as? String==id}),
   (node["TailscaleIPs"] as? [String])?.contains(peer)==true,node["Online"] as? Bool==true,
   (node["PeerRelay"] as? String ?? "").isEmpty,node["ExitNode"] as? Bool != true,
   let addr=node["CurAddr"] as? String,let endpoint=addr.split(separator:":").first.map(String.init),
   inet_addr(endpoint) != INADDR_NONE,addr.split(separator:":").count==2 else{return "未确认设备直连"}
  let outer=iface(endpoint)
  guard iface(peer).hasPrefix("utun"),outer.range(of:"^en[0-9]+$",options:.regularExpression) != nil else{return "出口不是物理网卡"}
  let socket="/var/run/clash-verge-service/users/\(getuid())/verge-mihomo.sock"
  guard let audit=run("/usr/bin/curl",["-q","-fsS","--max-time","0.45","--noproxy","*","--unix-socket",socket,"http://localhost/connections"]),
   clean(audit,peer:peer,endpoint:endpoint) else{return "Clash 命中或审计不可用"}
  let ping=text(cli,["ping","--c","1","--timeout","800ms",peer])
  guard ping.contains(" via "+addr+" in "),!ping.contains("DERP") else{return "直连探测失败或经过中继"}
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
