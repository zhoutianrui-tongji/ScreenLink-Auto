import Cocoa
import ScreenCaptureKit
import VideoToolbox
import Network
import CryptoKit

let queue=DispatchQueue(label:"link")
let prefs=UserDefaults.standard
let base=FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Library/Application Support/ScreenLinkAuto")
let token=try! Data(contentsOf:base.appendingPathComponent("pair.key"))
precondition(token.count==32)
let app=NSApplication.shared
let status=NSStatusBar.system.statusItem(withLength:NSStatusItem.variableLength)
var peers=[String:(String,String)]()
var message="等待 Tailscale"
var listener:Listener?, current:Session?, binding="", allowed="", paused=CommandLine.arguments.contains("--paused") || prefs.bool(forKey:"guardPaused")
func display(_ text:String,_ live:Bool=false){
 DispatchQueue.main.async{
  message=text;status.button?.title=live ? "● 2K":"SL";status.button?.toolTip=text
 }
}
let diagQueue=DispatchQueue(label:"diag")
func diag(_ text:String){
 diagQueue.async{
  let f=base.appendingPathComponent("diag.log")
  let line=String(format:"%.3f ",Date().timeIntervalSince1970)+text+"\n"
  if let a=try? FileManager.default.attributesOfItem(atPath:f.path),let n=a[.size] as? Int,n>524288{
   try? FileManager.default.removeItem(at:f)
  }
  if let h=try? FileHandle(forWritingTo:f){h.seekToEndOfFile();h.write(line.data(using:.utf8)!);try? h.close()}
  else{try? line.data(using:.utf8)!.write(to:f)}
 }
}
func packet(_ s:CMSampleBuffer)->Data? {
 guard let block=s.dataBuffer,let desc=s.formatDescription else{return nil}
 var data=Data()
 let start:[UInt8]=[0,0,0,1]
 let props=CMSampleBufferGetSampleAttachmentsArray(s,createIfNecessary:false) as? [[String:Any]]
 if props?.first?[kCMSampleAttachmentKey_NotSync as String] as? Bool != true {
  for i in 0...1 {
   var ptr:UnsafePointer<UInt8>?,n=0
   guard CMVideoFormatDescriptionGetH264ParameterSetAtIndex(desc,parameterSetIndex:i,parameterSetPointerOut:&ptr,parameterSetSizeOut:&n,parameterSetCountOut:nil,nalUnitHeaderLengthOut:nil)==0,let p=ptr else{return nil}
   data.append(contentsOf:start);data.append(p,count:n)
  }
 }
 let length=CMBlockBufferGetDataLength(block)
 var bytes=[UInt8](repeating:0,count:length)
 guard CMBlockBufferCopyDataBytes(block,atOffset:0,dataLength:length,destination:&bytes)==0 else{return nil}
 var i=0
 while i+4<=length {
  let n=bytes[i..<i+4].reduce(0){($0 << 8)+Int($1)};i+=4
  guard n>0,i+n<=length else{return nil}
  data.append(contentsOf:start);data.append(contentsOf:bytes[i..<i+n]);i+=n
 }
 return data
}
// TCP authenticates both mode and ephemeral destination. UDP stays inside Tailscale.
final class VideoDatagrams {
 let fd:Int32
 let prefix:Data
 let group:Int
 var sequence:UInt32=0
 init?(_ tcp:Int32,_ tag:Data,group:Int=8){
  self.group=group
  var local=sockaddr_in(),peer=sockaddr_in()
  var len=socklen_t(MemoryLayout<sockaddr_in>.size)
  let n=len
  let f=socket(AF_INET,SOCK_DGRAM,0)
  guard f>=0 else{return nil}
  var buf:Int32=524288
  setsockopt(f,SOL_SOCKET,SO_SNDBUF,&buf,4)
  guard withUnsafeMutablePointer(to:&local,{p in p.withMemoryRebound(to:sockaddr.self,capacity:1){getsockname(tcp,$0,&len)==0 && Darwin.bind(f,$0,n)==0}}),
        withUnsafeMutablePointer(to:&peer,{p in p.withMemoryRebound(to:sockaddr.self,capacity:1){getpeername(tcp,$0,&len)==0 && Darwin.connect(f,$0,n)==0}}) else{Darwin.close(f);return nil}
  fd=f;prefix=tag
 }
 deinit{Darwin.close(fd)}
 func push(_ data:Data,_ permit:Permit)->Bool{
  let mtu=1160
  // Pace datagrams evenly instead of bursting a whole group, so Wi-Fi queues stay shallow.
  let pace:UInt64=250_000
  var next=DispatchTime.now().uptimeNanoseconds
  var burst=2
  guard data.count<=8388608 else{return false}
  sequence &+= 1
  var header=prefix
  var seq=sequence.bigEndian,size=UInt32(data.count).bigEndian
  withUnsafeBytes(of:&seq){header.append(contentsOf:$0)}
  withUnsafeBytes(of:&size){header.append(contentsOf:$0)}
  var packet=[UInt8](repeating:0,count:mtu+20)
  packet.replaceSubrange(0..<16,with:header)
  func emit(_ ix:Int,_ count:Int)->Bool{
   packet[16]=UInt8(ix>>8);packet[17]=UInt8(ix&255)
   let now=DispatchTime.now().uptimeNanoseconds
   if burst>0{burst-=1;next=now}
   else if now<next{
    var req=timespec(tv_sec:0,tv_nsec:Int(next-now))
    nanosleep(&req,nil)
   }
   guard permit.valid else{return false}
   let ok=packet.withUnsafeBytes{Darwin.send(fd,$0.baseAddress!,20+count,0)==20+count}
   next=max(next,DispatchTime.now().uptimeNanoseconds)+pace
   return ok
  }
  if data.isEmpty{return emit(0,0)}
  let count=(data.count+mtu-1)/mtu
  return data.withUnsafeBytes{(raw:UnsafeRawBufferPointer)->Bool in
   let g=group
   for first in stride(from:0,to:count,by:g){
    var parity=[UInt64](repeating:0,count:mtu/8)
    let end=min(first+g,count)
    for i in first..<end{
     let length=min(mtu,data.count-i*mtu)
     packet.withUnsafeMutableBytes{(dest:UnsafeMutableRawBufferPointer) in
      let d=dest.baseAddress!.advanced(by:20)
      if length<mtu{memset(d,0,mtu)}
      memcpy(d,raw.baseAddress!.advanced(by:i*mtu),length)
      if count>1{for k in parity.indices{parity[k] ^= dest.loadUnaligned(fromByteOffset:20+k*8,as:UInt64.self)}}
     }
     if !emit(i,length){return false}
    }
    if count>1{
     parity.withUnsafeBytes{packet.replaceSubrange(20..<(20+mtu),with:$0)}
     if !emit(0x8000+first/g,mtu){return false}
    }
   }
   return true
  }
 }
}

final class Session:NSObject,SCStreamOutput,SCStreamDelegate {
 let permit=Permit()
 var checkingPath=false,startedCapture=false,failures=0
 var pathTimer:DispatchSourceTimer?
 func trip(_ reason:String){
  guard current===self else{return}
  diag("TRIP: "+reason)
  permit.stop()
  prefs.set(true,forKey:"guardPaused")
  close("流量保护 · "+reason)
  listener=nil;binding=""
  DispatchQueue.main.async{paused=true}
 }
 func inspect(){
  guard current===self else{return}
  if startedCapture && !permit.valid{trip("检查已过期");return}
  if checkingPath{return}
  checkingPath=true
  let parts=binding.split(separator:"|").map(String.init)
  guard parts.count==2,let id=prefs.string(forKey:"peer") else{trip("配对异常");return}
  let start=DispatchTime.now().uptimeNanoseconds
  DispatchQueue.global(qos:.utility).async{[weak self] in
   let error=DirectGuard.check(local:parts[0],peer:parts[1],id:id)
   let ms=Int((DispatchTime.now().uptimeNanoseconds-start)/1_000_000)
   queue.async{[weak self] in
    guard let s=self,current===s else{return}
    s.checkingPath=false
    diag("guard \(error ?? "ok") \(ms)ms failures=\(s.failures) valid=\(s.permit.valid) started=\(s.startedCapture)")
    if let error=error{
     if error.hasPrefix("Clash 命中"){s.trip(error);return}
     s.failures+=1
     if s.failures>=2{s.trip(error);return}
     // Transient failure: retry shortly instead of pausing.
     queue.asyncAfter(deadline:.now()+1.5){[weak s] in s?.inspect()}
     return
    }
    s.failures=0
    if s.startedCapture && !s.permit.valid{s.trip("检查超时");return}
    s.permit.renew(start)
    guard s.permit.valid else{s.trip("检查超时");return}
    if !s.startedCapture{s.startedCapture=true;s.capture()}
   }
  }
 }
 let conn:Link
 var udp:VideoDatagrams?,forceIDR=false,lastIDR=Date.distantPast
 var bitrate=18_000_000
 var enc:VTCompressionSession?,cap:SCStream?,pending=0,active=false
 var timer:DispatchSourceTimer?,last=Date(),began=Date()
 var challenge=Data((0..<32).map{_ in UInt8.random(in:0...255)})
 init(_ c:Link){conn=c}
 func start(){
  conn.send(challenge){[weak self] ok in if !ok{self?.close()}}
  conn.receive(32){[weak self] data in
   guard let s=self,current===s else{return}
   guard let data=data else{s.close();return}
   let key=SymmetricKey(data:token)
   let okU2=HMAC<SHA256>.isValidAuthenticationCode(data,authenticating:s.challenge+Data([85,50]),using:key)
   let okT2=HMAC<SHA256>.isValidAuthenticationCode(data,authenticating:s.challenge+Data([84,50]),using:key)
   let okU1=HMAC<SHA256>.isValidAuthenticationCode(data,authenticating:s.challenge+Data([85,49]),using:key)
   let okT1=HMAC<SHA256>.isValidAuthenticationCode(data,authenticating:s.challenge+Data([84,49]),using:key)
   diag("handshake U2=\(okU2) T2=\(okT2) U1=\(okU1) T1=\(okT1)")
   if okU2||okU1{
    guard let u=VideoDatagrams(s.conn.fd,Data(s.challenge.prefix(8)),group:okU2 ? 4:8) else{s.close("udp init failed");return}
    s.udp=u
   }else if !okT2 && !okT1{s.close("请确认 Windows 已升级到 3.1 并使用同一配对文件");return}
   s.active=true
   s.control()
   let poll=DispatchSource.makeTimerSource(queue:queue);s.pathTimer=poll
   poll.schedule(deadline:.now(),repeating:.milliseconds(5000))
   poll.setEventHandler{[weak s] in s?.inspect()};poll.resume()
  }
  let t=DispatchSource.makeTimerSource(queue:queue);timer=t
  t.schedule(deadline:.now()+1,repeating:1)
  t.setEventHandler{[weak self] in
   guard let s=self else{return}
   if !s.active && Date().timeIntervalSince(s.began)>5{s.close();return}
   if s.startedCapture && Date().timeIntervalSince(s.last)>0.7{s.write(Data())}
  };t.resume()
 }
 func control(){
  conn.receive(1){[weak self] b in
   guard let s=self,current===s else{return}
   guard s.udp != nil,let v=b?.first else{s.close();return}
   if v==75{
    if Date().timeIntervalSince(s.lastIDR)>0.15{s.forceIDR=true;s.lastIDR=Date()}
   }else if v<=2{
    s.setBitrate(v==0 ? 18_000_000 : v==1 ? 12_000_000 : 8_000_000)
   }else{s.close();return}
   s.control()
  }
 }
 func setBitrate(_ bps:Int){
  diag("bitrate -> \(bps)")
  bitrate=bps
  guard let e=enc else{return}
  VTSessionSetProperty(e,key:kVTCompressionPropertyKey_AverageBitRate,value:NSNumber(value:bps))
  let limits=[Double(bps)*1.5/8.0,1.0] as NSArray
  VTSessionSetProperty(e,key:kVTCompressionPropertyKey_DataRateLimits,value:limits as CFArray)
 }
 func write(_ frame:Data){
  guard current===self else{return}
  guard permit.valid else{trip("授权已过期");return}
  if pending>24{close("网络积压，等待重连");return}
  last=Date();pending+=1
  if let u=udp{
   conn.writer.async{[weak self] in
    guard let auth=self?.permit else{return}
    let ok=u.push(frame,auth)
    queue.async{[weak self] in
     guard let s=self,current===s else{return}
     s.pending-=1
     if !auth.valid{s.trip("检查超时");return}
     if !ok{s.close("UDP 发送失败，等待兼容连接")}
    }
   }
   return
  }
  var len=UInt32(frame.count).bigEndian
  var d=Data(bytes:&len,count:4);d.append(frame)
  conn.send(d,permit){[weak self] ok in
   guard let s=self else{return};s.pending-=1;if !s.permit.valid{s.trip("检查超时");return};if !ok{s.close()}
  }
 }
 func close(_ reason:String="已就绪，等待 Windows 全屏 UU"){
  guard current===self else{return}
  diag("close: "+reason)
  permit.stop();pathTimer?.cancel();current=nil;timer?.cancel();conn.cancel();udp=nil
  cap?.stopCapture(completionHandler:{_ in});cap=nil
  if let e=enc{VTCompressionSessionInvalidate(e);enc=nil}
  display(reason)
 }
 func capture(){
  guard CGPreflightScreenCaptureAccess() else{diag("capture permission denied");close("请从 SL 菜单授权屏幕录制");return}
  diag("capture start")
  SCShareableContent.getExcludingDesktopWindows(false,onScreenWindowsOnly:true){[weak self] content,_ in
   queue.async{[weak self] in
    guard let s=self,current===s else{return}
    guard let screen=content?.displays.first(where:{$0.displayID==CGMainDisplayID() && CGDisplayIsBuiltin($0.displayID)==0 && $0.width==2560 && $0.height==1440}) else{s.close("主屏须为外接 P6，缩放为 2560 × 1440");return}
    guard s.encoder() else{s.close("硬件编码不可用");return}
    let cfg=SCStreamConfiguration();cfg.width=2560;cfg.height=1440
    cfg.minimumFrameInterval=CMTime(value:1,timescale:60);cfg.queueDepth=3;cfg.showsCursor=prefs.bool(forKey:"videoCursor")
    cfg.pixelFormat=kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange
    let st=SCStream(filter:SCContentFilter(display:screen,excludingWindows:[]),configuration:cfg,delegate:s)
    s.cap=st
    do{try st.addStreamOutput(s,type:.screen,sampleHandlerQueue:queue)}catch{s.close("创建屏幕流失败");return}
    st.startCapture{[weak s] error in queue.async{[weak s] in
     guard let s=s,current===s else{return}
     if error != nil{s.close("启动失败，请检查屏幕录制授权")}else{display("正在共享 P6 · 2560 × 1440 · 上限 60 FPS · "+(s.udp==nil ? "TCP":"UDP"),true)}
    }}
   }
  }
 }
 func encoder()->Bool{
  if prepare(true){return true}
  if let e=enc{VTCompressionSessionInvalidate(e);enc=nil}
  return prepare(false)
 }
 func prepare(_ fast:Bool)->Bool{
  let spec=[kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder:true,kVTVideoEncoderSpecification_EnableLowLatencyRateControl:fast] as CFDictionary
  guard VTCompressionSessionCreate(allocator:nil,width:2560,height:1440,codecType:kCMVideoCodecType_H264,encoderSpecification:spec,imageBufferAttributes:nil,compressedDataAllocator:nil,outputCallback:nil,refcon:nil,compressionSessionOut:&enc)==0,let e=enc else{return false}

  let settings:[CFString:Any]=[kVTCompressionPropertyKey_RealTime:true,kVTCompressionPropertyKey_AllowFrameReordering:false,kVTCompressionPropertyKey_ProfileLevel:kVTProfileLevel_H264_High_AutoLevel,kVTCompressionPropertyKey_AverageBitRate:bitrate,kVTCompressionPropertyKey_DataRateLimits:[Double(bitrate)*1.5/8.0,1.0] as [Any],kVTCompressionPropertyKey_ExpectedFrameRate:60,kVTCompressionPropertyKey_MaxKeyFrameInterval:240]
  return VTSessionSetProperties(e,propertyDictionary:settings as CFDictionary)==0 && VTCompressionSessionPrepareToEncodeFrames(e)==0
 }
 func stream(_ stream:SCStream,didStopWithError error:Error){queue.async{[weak self] in self?.close()}}
 func stream(_ stream:SCStream,didOutputSampleBuffer sample:CMSampleBuffer,of type:SCStreamOutputType){
  guard current===self,let e=enc,let img=sample.imageBuffer else{return}
  guard permit.valid else{trip("检查过期");return}
  guard pending < (udp==nil ? 3:2) else{return}
  if let a=CMSampleBufferGetSampleAttachmentsArray(sample,createIfNecessary:false) as? [[SCStreamFrameInfo:Any]],let n=a.first?[.status] as? Int,n != SCFrameStatus.complete.rawValue{return}
  let props:CFDictionary?=forceIDR ? [kVTEncodeFrameOptionKey_ForceKeyFrame:true] as CFDictionary : nil
  forceIDR=false
  let result=VTCompressionSessionEncodeFrame(e,imageBuffer:img,presentationTimeStamp:sample.presentationTimeStamp,duration:CMTime(value:1,timescale:60),frameProperties:props,infoFlagsOut:nil){[weak self] code,_,out in
   guard code==0,let out=out,let d=packet(out) else{return}
   queue.async{[weak self] in self?.write(d)}
  }
  if result != 0{close("编码失败")}
 }
}
final class Link {
 let fd:Int32
 let writer=DispatchQueue(label:"link.write",qos:.userInteractive)
 init(_ f:Int32){
  fd=f
  var one:Int32=1
  var timeout=timeval(tv_sec:3,tv_usec:0)
  setsockopt(f,SOL_SOCKET,SO_NOSIGPIPE,&one,4)
  setsockopt(f,IPPROTO_TCP,TCP_NODELAY,&one,4)
  setsockopt(f,SOL_SOCKET,SO_SNDTIMEO,&timeout,socklen_t(MemoryLayout<timeval>.size))
 }
 deinit{Darwin.close(fd)}
 func cancel(){shutdown(fd,SHUT_RDWR)}
 func send(_ data:Data,_ permit:Permit?=nil,_ completed:@escaping (Bool)->Void){
  writer.async{[self] in
   let ok=data.withUnsafeBytes{(bytes:UnsafeRawBufferPointer)->Bool in
    var index=0
    while index<bytes.count{
     if let permit=permit,!permit.valid{return false}
     let n=Darwin.send(fd,bytes.baseAddress!.advanced(by:index),bytes.count-index,0)
     if n<0 && errno==EINTR{continue}
     if n<=0{return false}
     index+=n
    }
    return true
   }
   queue.async{completed(ok)}
  }
 }
 func receive(_ count:Int,_ completed:@escaping (Data?)->Void){
  DispatchQueue.global(qos:.utility).async{[self] in
   var bytes=[UInt8](repeating:0,count:count)
   let n=Darwin.recv(fd,&bytes,count,MSG_WAITALL)
   let value=n==count ? Data(bytes):nil
   queue.async{completed(value)}
  }
 }
}
final class Listener {
 let source:DispatchSourceRead
 init?(_ ip:String,_ peer:String){
  let f=socket(AF_INET,SOCK_STREAM,0)
  guard f>=0 else{return nil}
  var a=sockaddr_in()
  a.sin_len=UInt8(MemoryLayout<sockaddr_in>.size)
  a.sin_family=sa_family_t(AF_INET);a.sin_port=UInt16(48726).bigEndian
  var one:Int32=1
  setsockopt(f,SOL_SOCKET,SO_REUSEADDR,&one,4)
  guard inet_pton(AF_INET,ip,&a.sin_addr)==1,a.sin_addr.s_addr != 0,
   withUnsafePointer(to:&a,{ptr in ptr.withMemoryRebound(to:sockaddr.self,capacity:1){Darwin.bind(f,$0,socklen_t(MemoryLayout<sockaddr_in>.size))}})==0,
   listen(f,4)==0,fcntl(f,F_SETFL,O_NONBLOCK)==0 else{Darwin.close(f);return nil}
  source=DispatchSource.makeReadSource(fileDescriptor:f,queue:queue)
  source.setCancelHandler{Darwin.close(f)}
  source.setEventHandler{[weak self] in
   guard let self=self,listener===self else{return}
   var remote=sockaddr_in(),size=socklen_t(MemoryLayout<sockaddr_in>.size)
   let c=withUnsafeMutablePointer(to:&remote){ptr in ptr.withMemoryRebound(to:sockaddr.self,capacity:1){accept(f,$0,&size)}}
   guard c>=0 else{return}
   guard current==nil,remote.sin_addr.s_addr==inet_addr(peer),fcntl(c,F_SETFL,0)==0 else{Darwin.close(c);return}
   current=Session(Link(c));current?.start()
  }
  source.resume()
 }
 deinit{source.cancel()}
}
func configure(_ local:String,_ remote:String,_ reason:String){
 let key=local+"|"+remote
 if binding==key && listener != nil{return}
 current?.close();listener=nil;binding=""
 guard !prefs.bool(forKey:"guardPaused") else{display("流量保护已暂停，点恢复重新验证");return}
 guard !local.isEmpty,!remote.isEmpty else{display(reason);return}
 binding=key
 listener=Listener(local,remote)
 if listener==nil{display("监听失败，点刷新设备列表重试");return}
 display(CGPreflightScreenCaptureAccess() ? "已就绪，等待 Windows 全屏 UU":"请从 SL 菜单授权屏幕录制")
}
struct Node:Decodable{let ID:String;let HostName:String;let OS:String;let TailscaleIPs:[String]?}
struct Info:Decodable{let BackendState:String;let TailscaleIPs:[String]?;let Peer:[String:Node]?}
func ip(_ a:[String]?)->String {
 a?.first(where:{x in let v=x.split(separator:".");return v.count==4 && v[0]=="100" && (64...127).contains(Int(v[1]) ?? 0)}) ?? ""
}
// Watch local interfaces only. Never start Tailscale or query it on a timer.
func tunnelAddress()->String {
 var list:UnsafeMutablePointer<ifaddrs>?
 guard getifaddrs(&list)==0,let first=list else{return ""}
 defer{freeifaddrs(list)}
 var item:UnsafeMutablePointer<ifaddrs>?=first
 while let ptr=item {
  let entry=ptr.pointee;item=entry.ifa_next
  guard String(cString:entry.ifa_name).hasPrefix("utun"),let sa=entry.ifa_addr,sa.pointee.sa_family==AF_INET else{continue}
  var buf=[CChar](repeating:0,count:Int(NI_MAXHOST))
  if getnameinfo(sa,socklen_t(sa.pointee.sa_len),&buf,socklen_t(buf.count),nil,0,NI_NUMERICHOST)==0{
   let address=ip([String(cString:buf)])
   if !address.isEmpty{return address}
  }
 }
 return ""
}
var lastTunnel="",checking=false
func networkChanged(){
 if paused{display("已暂停 · 点恢复重新验证直连");return}
 let addr=tunnelAddress()
 guard addr != lastTunnel else{return}
 lastTunnel=addr
 peers.removeAll()
 queue.async{configure("","","等待 Tailscale 连接或手动刷新设备")}
 if !addr.isEmpty && prefs.string(forKey:"peer") != nil {update()}
}
func update(){
 if paused||checking{return}
 let tunnel=tunnelAddress()
 guard !tunnel.isEmpty, !NSRunningApplication.runningApplications(withBundleIdentifier:"io.tailscale.ipn.macsys").isEmpty else{
  peers.removeAll()
  queue.async{configure("","","Tailscale 未连接 · 登录后点刷新设备")}
  return
 }
 checking=true
 DispatchQueue.global(qos:.utility).async{
  let proc=Process(),pipe=Pipe()
  proc.executableURL=URL(fileURLWithPath:"/Applications/Tailscale.app/Contents/MacOS/Tailscale")
  proc.environment=ProcessInfo.processInfo.environment.merging(["TAILSCALE_BE_CLI":"1"]){_,new in new};proc.arguments=["status","--json"];proc.standardOutput=pipe;proc.standardError=FileHandle.nullDevice
  var info:Info?
  if let _ = try? proc.run(){
   DispatchQueue.global().asyncAfter(deadline:.now()+6){if proc.isRunning{proc.terminate()}}
   let data=pipe.fileHandleForReading.readDataToEndOfFile();proc.waitUntilExit()
   info=try? JSONDecoder().decode(Info.self,from:data)
  }
  DispatchQueue.main.async{
   checking=false;if paused{return}
   peers.removeAll()
   guard let data=info,data.BackendState=="Running",ip(data.TailscaleIPs)==tunnel,tunnelAddress()==tunnel else{
    queue.async{configure("","","请先连接 Tailscale")};return
   }
   for n in data.Peer?.values ?? [:].values where n.OS.lowercased()=="windows" && !ip(n.TailscaleIPs).isEmpty{peers[n.ID]=(n.HostName,ip(n.TailscaleIPs))}
   guard let id=prefs.string(forKey:"peer"),let p=peers[id] else{queue.async{configure("","","从 SL 菜单选择允许的 Windows")};return}
   queue.async{configure(ip(data.TailscaleIPs),p.1,"等待连接")}
  }
 }
}
class Menu:NSObject,NSMenuDelegate{
 @objc func cursor(){
  let on = !prefs.bool(forKey:"videoCursor")
  prefs.set(on,forKey:"videoCursor")
  queue.async{current?.close("光标设置已更新，等待重连")}
 }
 @objc func refresh(){update()}
 @objc func choose(_ item:NSMenuItem){
  prefs.set(item.representedObject as? String,forKey:"peer")
  queue.async{configure("","","更新配对")};update()
 }
 @objc func consent(){
  if !CGRequestScreenCaptureAccess(){NSWorkspace.shared.open(URL(string:"x-apple.systempreferences:com.apple.preference.security?Privacy_ScreenCapture")!)}
 }
 @objc func toggle(){
  paused.toggle();prefs.set(paused,forKey:"guardPaused");if paused{queue.async{configure("","","已暂停")}}else{lastTunnel=tunnelAddress();update()}
 }
 @objc func quit(){NSApp.terminate(nil)}
 func menuNeedsUpdate(_ m:NSMenu){
  m.removeAllItems()
  func add(_ name:String,_ act:Selector?=nil)->NSMenuItem{let i=NSMenuItem(title:name,action:act,keyEquivalent:"");i.target=self;m.addItem(i);return i}
  _=add("ScreenLink Auto  ·  "+message)
  let cursorItem=add("在视频中显示 Mac 光标",#selector(cursor))
  cursorItem.state=prefs.bool(forKey:"videoCursor") ? .on : .off
  _=add("流量保护 · 仅限直连 · 检查异常即停")
  _=add("刷新设备列表",#selector(refresh))
  if !CGPreflightScreenCaptureAccess(){_=add("允许屏幕录制…",#selector(consent))}
  m.addItem(.separator());_=add("只允许所选 Windows 设备")
  for (id,n) in peers{
   let i=add(n.0+"  ·  "+n.1,#selector(choose(_:)));i.representedObject=id
   if prefs.string(forKey:"peer")==id{i.state = .on}
  }
  _=add("取消设备授权",#selector(choose(_:)))
  m.addItem(.separator());_=add(paused ? "恢复":"暂停并断开",#selector(toggle));_=add("退出",#selector(quit))
 }
}
app.setActivationPolicy(.accessory)
let menu=NSMenu(),delegate=Menu()
menu.delegate=delegate;status.button?.title="SL";status.menu=menu
message="登录 Tailscale 后点刷新设备列表"
let monitor=NWPathMonitor()
monitor.pathUpdateHandler={_ in
 diag("NWPathMonitor update")
 // A path update can be benign (route attributes, Tailscale activity); force an immediate
 // re-verification instead of pausing. A real path problem makes the check fail and trip.
 queue.async{if let s=current,s.startedCapture{s.inspect()}}
 DispatchQueue.main.async{networkChanged()}
}
monitor.start(queue:DispatchQueue.global(qos:.utility))
networkChanged()
if !CGPreflightScreenCaptureAccess(){display("需要录屏权限，点 SL 允许屏幕录制")}
app.run()
