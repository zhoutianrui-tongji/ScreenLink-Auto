import Foundation
@main struct Tests {
 static func main(){
  func pass(_ s:String)->Bool{DirectGuard.clean(Data(s.utf8),peer:"100.64.0.2",endpoint:"192.0.2.1")}
  precondition(pass(#"{"connections":[{"metadata":{"process":"Browser"}}]}"#))
  for item in ["invalid","{}",#"{"connections":[{"metadata":{"processPath":"/Applications/Tailscale.app"}}]}"#,#"{"connections":[{"metadata":{"destinationIP":"192.0.2.1"}}]}"#,#"{"connections":[{"metadata":{"destinationPort":"48726"}}]}"#]{precondition(!pass(item))}
  let report="io.tailscale.ip.42,,0,1,\nudp4 *:41641<->*:*,en0,7,1,\n"
  let baseline=DirectGuard.counters(report)
  let more=report.replacingOccurrences(of:",7,1,",with:",7,125,")
  precondition(DirectGuard.physical(baseline,DirectGuard.counters(more))=="en0")
  precondition(DirectGuard.physical(baseline,baseline)==nil)
  let v=report.replacingOccurrences(of:"en0",with:"utun5")
  precondition(DirectGuard.physical(DirectGuard.counters(v),DirectGuard.counters(v.replacingOccurrences(of:",7,1,",with:",7,125,")))==nil)
  let a=Permit();precondition(!a.valid);a.renew(DispatchTime.now().uptimeNanoseconds);precondition(a.valid);a.stop();precondition(!a.valid)
  print("guard fixtures passed")
  if CommandLine.arguments.contains("--live"),let d=DirectGuard.run(DirectGuard.cli,["status","--json"]),let obj=try? JSONSerialization.jsonObject(with:d) as? [String:Any],let nodes=obj["Peer"] as? [String:[String:Any]],let n=nodes.values.first(where:{$0["OS"] as? String=="windows"}){
   print(DirectGuard.check(local:(obj["TailscaleIPs"] as! [String])[0],peer:(n["TailscaleIPs"] as! [String])[0],id:n["ID"] as! String) ?? "direct route verified")
  }
 }
}
