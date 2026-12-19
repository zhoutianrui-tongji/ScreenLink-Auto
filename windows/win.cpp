#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0a00
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#define COBJMACROS
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shellapi.h>
#include <bcrypt.h>
#include <initguid.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mftransform.h>
#include <mferror.h>
#include <strmif.h>
#include <stdio.h>
#include <wchar.h>
DEFINE_GUID(Decoder,0x62ce7e72,0x4c71,0x4d20,0xb1,0x5d,0x45,0x28,0x31,0xa8,0x7d,0x9d);
const int W=2560,H=1440;
static HWND layer,target;
static NOTIFYICONDATAW icon;
static RECT bounds;
static volatile LONG generation,worker,ready,dirty,problem;
static volatile LONG decoded,received;
static volatile LONG shown;
static WCHAR metrics[128]=L"等待首次视频统计";
static BYTE secret[32];
static sockaddr_in dest;
static bool testing=false;
#include "policy.h"
static BOOL paused,adaptive=FALSE;
static Policy policy;
static volatile LONG skipped;
static bool quickKey;
static int clipTop=0;
static bool clipToolbar(int height){
 if(height==clipTop)return true;
 HRGN region=height?CreateRectRgn(0,height,bounds.right-bounds.left,bounds.bottom-bounds.top):NULL;
 if(height&&!region)return false;
 if(!SetWindowRgn(layer,region,TRUE)){if(region)DeleteObject(region);return false;}
 clipTop=height;
 InterlockedExchange(&dirty,1);
 return true;
}
static bool revealUU(){
 POINT pt;if(!GetCursorPos(&pt))return false;
 static POINT previous={};static DWORD lastInput;
 LASTINPUTINFO info={sizeof(info)};
 bool action=false;
 if(adaptive&&GetLastInputInfo(&info)){
  action=lastInput&&lastInput!=info.dwTime&&pt.x==previous.x&&pt.y==previous.y;
  lastInput=info.dwTime;
 }
 previous=pt;
 bool down=((GetAsyncKeyState(VK_LBUTTON)|GetAsyncKeyState(VK_RBUTTON))&0x8000)!=0;
 int h=bounds.bottom-bounds.top;
 auto now=GetTickCount64();
 policy.reveal(now,pt.y-bounds.top,h,PtInRect(&bounds,pt),down,action,adaptive);
 int offset=policy.bar?policy.band:0;
 if(!clipToolbar(offset))return true;
 return now<policy.activeUntil;
}
static UINT trayRestart;
static WCHAR selected[1024]={},configFile[MAX_PATH]={};
static WCHAR recent[176]=L"上次 · 还未识别 UU，请在 UU 中按 Ctrl+Alt+8";
static bool desktopTool(const WCHAR *path){
 const WCHAR *n=wcsrchr(path,92);if(!n)return false;
 return !_wcsnicmp(n+1,L"coodesker",9)||!_wcsicmp(n+1,L"explorer.exe");
}
static void setupFile(){
 if(!GetModuleFileNameW(NULL,configFile,MAX_PATH))return;
 WCHAR *last=wcsrchr(configFile,L'\\');if(!last||last-configFile>MAX_PATH-16)return;
 wcscpy(last,L"\\uu-window.bin");
 FILE *f=_wfopen(configFile,L"rb");if(f){fread(selected,sizeof(WCHAR),1023,f);fclose(f);if(desktopTool(selected))selected[0]=0;}
}
static int state=-1;
static volatile LONG phase,failCode;
static DWORD attempts;static volatile LONG drawn;
static ULONGLONG until,started,elapsed;
static const WCHAR *steps[]={L"等待全屏",L"启动接收",L"连接 TCP",L"等待 Mac 握手",L"准备解码",L"等待视频帧",L"已收到视频",L"已解码",L"已绘制"};
static void stage(LONG n){if(phase<n)InterlockedExchange(&phase,n);}
#include "convert.h"
static unsigned int image[3][W*H];
static int reading=-1;
static long long arrival[3];
static volatile LONG lowMode;
static WCHAR localTime[160]=L"等待接收端计时";
static long long totalLocal;
static LONG localCount,peakLocal;
static volatile LONG convUs,converted;
static long long drawUs;
static LARGE_INTEGER frequency;
static WCHAR timing[160]=L"等候全屏统计";
static long long nowTicks(){ LARGE_INTEGER n; QueryPerformanceCounter(&n);return n.QuadPart; }
static LONG micros(long long t){return (LONG)((nowTicks()-t)*1000000/frequency.QuadPart);}
static int front;
static SRWLOCK guard=SRWLOCK_INIT;
static const WCHAR *texts[]={L"待机 · 等待全屏 UU 远程",L"高清共享中 · 双击暂停",L"已暂停 · 双击恢复",L"正在通过 Tailscale 连接 Mac",L"连接失败 · 检查 SL 设备授权和 Tailscale",L"请将 UU 远程设为全屏，等比适应",L"解码失败 · 请检查 Windows 媒体功能",L"未收到画面 · 检查配对和 Mac 录屏授权",L"Tailscale 地址不可用 · 请检查 Windows 登录",L"已连通端口 · 未收到 Mac 握手",L"配对响应发送失败",L"接收线程启动失败"};
static void status(int s){
 if(s==state)return;
 if(s>=1&&s!=2)swprintf(recent,176,L"上次 · %ls",texts[s]);
 state=s;icon.uFlags=NIF_TIP;
 swprintf(icon.szTip,128,L"ScreenLink Auto · %ls",texts[s]);
 Shell_NotifyIconW(NIM_MODIFY,&icon);
}
template<class T>struct Ref{
 T *p=nullptr;
 ~Ref(){if(p)p->Release();}
 T **out(){return &p;}
 T *operator->(){return p;}
};
#include "gpu.h"
#include "udp.h"
static void report(){
 static ULONGLONG stamp=0;if(!stamp)stamp=GetTickCount64();
 ULONGLONG t=GetTickCount64(),dt=t-stamp;
 if(dt<2000)return;
 LONG displayed=InterlockedExchange(&shown,0);
 LONG frames=InterlockedExchange(&decoded,0),bytes=InterlockedExchange(&received,0);
 LONG color=InterlockedExchange(&convUs,0),convertedFrames=InterlockedExchange(&converted,0);
 if(state==1&&frames>0){
  if(gpuMode){
   localCount=InterlockedExchange(&gpuCount,0);totalLocal=InterlockedExchange(&gpuTime,0);peakLocal=InterlockedExchange(&gpuMax,0);
  }
  if(localCount)swprintf(localTime,160,L"收齐帧到绘制 · 平均 %.1f ms · 峰值 %.1f ms",totalLocal/1000.0/localCount,peakLocal/1000.0);
  swprintf(timing,160,L"每帧转换 %.2f ms · 绘制调用 %.2f ms · 屏幕 %ld × %ld",color/1000.0/(convertedFrames?convertedFrames:1),displayed?drawUs/1000.0/displayed:0.0,bounds.right-bounds.left,bounds.bottom-bounds.top);
  if(gpuMode)swprintf(timing,160,L"NV12 显存 · D3D11 提交 · 屏幕 %ld × %ld",bounds.right-bounds.left,bounds.bottom-bounds.top);
  swprintf(metrics,128,L"2560×1440 · 解码 %lu FPS · 绘制 %lu FPS · %.1f Mbps",(unsigned long)((frames*1000+dt/2)/dt),(unsigned long)((displayed*1000+dt/2)/dt),bytes*0.008/dt);
  icon.uFlags=NIF_TIP;swprintf(icon.szTip,128,L"ScreenLink · %ls",metrics);Shell_NotifyIconW(NIM_MODIFY,&icon);
 }
 stamp=t;drawUs=0;totalLocal=0;localCount=peakLocal=0;
}
static BOOL isApp(HWND h,BOOL browser){
 if(!h||!IsWindowVisible(h)||IsIconic(h))return FALSE;
 WCHAR title[512]={0},path[1024]={0};
 GetWindowTextW(h,title,512);
 if(browser&&!wcsstr(title,L"ScreenLink LIVE"))return FALSE;
 DWORD pid=0,n=1024;GetWindowThreadProcessId(h,&pid);
 HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!p)return FALSE;
 BOOL ok=QueryFullProcessImageNameW(p,0,path,&n);CloseHandle(p);if(!ok)return FALSE;
 if(selected[0]&&!browser)return !_wcsicmp(selected,path);
 WCHAR *name=wcsrchr(path,L'\\');if(!name)return FALSE;name++;
 if(browser)return !_wcsicmp(name,L"msedge.exe")||!_wcsicmp(name,L"chrome.exe");
 return !_wcsnicmp(name,L"UU_Remote",9)||!_wcsnicmp(name,L"UU-Remote",9)||!_wcsnicmp(name,L"UURemote",8)||!_wcsnicmp(name,L"UU远程",4)||
  (!_wcsnicmp(name,L"UU",2)&&wcsstr(title,L"UU远程")!=NULL);
}
static BOOL full(HWND h,RECT *out){
 MONITORINFO mi={0};mi.cbSize=sizeof(mi);
 if(!GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&mi))return FALSE;
 RECT r;if(!GetClientRect(h,&r))return FALSE;
 POINT pt={0,0};if(!ClientToScreen(h,&pt))return FALSE;
 OffsetRect(&r,pt.x,pt.y);*out=mi.rcMonitor;
 return abs(r.left-out->left)<=3&&abs(r.top-out->top)<=3&&abs(r.right-out->right)<=3&&abs(r.bottom-out->bottom)<=3;
}
static void paintNV(BYTE *p,int stride,long long inputTime){
 long long t=nowTicks();
 AcquireSRWLockShared(&guard);
 int slot=0;while(slot==front||slot==reading)slot++;
 ReleaseSRWLockShared(&guard);
 for(int y=0;y<H;y++){
  BYTE *Y=p+y*stride,*uv=p+(H+y/2)*stride;
  for(int x=0;x<W;x+=8)rgb8(Y+x,uv+x,image[slot]+y*W+x);
 }
 AcquireSRWLockExclusive(&guard);arrival[slot]=inputTime;front=slot;ReleaseSRWLockExclusive(&guard);
 InterlockedExchangeAdd(&convUs,micros(t));InterlockedIncrement(&converted);
 stage(7);InterlockedIncrement(&decoded);if(!InterlockedExchange(&dirty,1)&&!testing)PostMessageW(layer,WM_APP+2,0,0);
}
static volatile LONG hrCode,recoveries,units;
#define OK(x) do { HRESULT vhr=(x);if(FAILED(vhr)){hrCode=vhr;return false;} }while(0)
struct Video{
 Graphics graphics;
 bool gpu=false;
 SOCKET sock=INVALID_SOCKET;
 int bypass=0;
 bool newer(){
  if(sock==INVALID_SOCKET||testing||bypass>=3)return false;
  u_long bytes=0;DWORD size=0;
  if(ioctlsocket(sock,FIONREAD,&bytes)||bytes<5)return false;
  if(recv(sock,(char*)&size,4,MSG_PEEK)!=4)return false;
  size=ntohl(size);return size>0&&size<=bytes-4;
 }
 Ref<IMFTransform> dec;
 long long times[128]={};
 Ref<IMFSample> scratch;
 Ref<IMFMediaBuffer> buf;
 void clearScratch(){
  if(scratch.p){scratch.p->Release();scratch.p=nullptr;}
  if(buf.p){buf.p->Release();buf.p=nullptr;}
 }
 DWORD size=0;int pitch=W;LONGLONG pts=0;
 bool reset(){
  if(dec.p){dec->ProcessMessage(MFT_MESSAGE_COMMAND_FLUSH,0);dec.p->Release();dec.p=nullptr;}
  pts=0;size=0;pitch=W;return init();
 }
 bool output(){
  clearScratch();
  for(DWORD i=0;i<128;i++){
   Ref<IMFMediaType> mt;
   OK(dec->GetOutputAvailableType(0,i,mt.out()));
   GUID type={};mt->GetGUID(MF_MT_SUBTYPE,&type);
   if(!IsEqualGUID(type,MFVideoFormat_NV12))continue;
   UINT64 dims=0;mt->GetUINT64(MF_MT_FRAME_SIZE,&dims);
   if(dims&&dims!=(((UINT64)W<<32)|H))return false;
   OK(dec->SetOutputType(0,mt.p,0));
   UINT32 stride=W;mt->GetUINT32(MF_MT_DEFAULT_STRIDE,&stride);
   pitch=stride>=W&&stride<8192?stride:W;
   MFT_OUTPUT_STREAM_INFO inf={};OK(dec->GetOutputStreamInfo(0,&inf));
   if(gpu&&!(inf.dwFlags&(MFT_OUTPUT_STREAM_PROVIDES_SAMPLES|MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES)))return false;
   size=inf.cbSize>DWORD(pitch*H*3/2)?inf.cbSize:pitch*H*3/2;
   return size<64000000;
  }return false;
 }
 bool init(){
  OK(CoCreateInstance(Decoder,nullptr,CLSCTX_INPROC_SERVER,IID_IMFTransform,(void**)dec.out()));
  Ref<IMFAttributes> attrs;
  lowMode=0;
  if(SUCCEEDED(dec->GetAttributes(attrs.out()))&&SUCCEEDED(attrs->SetUINT32(MF_LOW_LATENCY,TRUE)))lowMode=1;
  Ref<ICodecAPI> api;
  if(SUCCEEDED(dec->QueryInterface(IID_ICodecAPI,(void**)api.out()))){
   VARIANT v={};v.vt=VT_BOOL;v.boolVal=VARIANT_TRUE;
   if(SUCCEEDED(api->SetValue(&MF_LOW_LATENCY,&v)))lowMode=2;
  }
  if(gpu){
   if(graphics.manager.p){if(!graphics.bindDecoder(dec.p))return false;}
   else if(!graphics.attach(dec.p))return false;
  }
  Ref<IMFMediaType> type;OK(MFCreateMediaType(type.out()));
  type->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video);type->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_H264);
  type->SetUINT64(MF_MT_FRAME_SIZE,((UINT64)W<<32)|H);
  type->SetUINT64(MF_MT_FRAME_RATE,((UINT64)60<<32)|1);
  type->SetUINT32(MF_MT_INTERLACE_MODE,MFVideoInterlace_Progressive);
  OK(dec->SetInputType(0,type.p,0));if(!output())return false;
  dec->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING,0);dec->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM,0);return true;
 }
 bool push(BYTE *src,DWORD n){
  times[(pts/166667)%128]=nowTicks();
  Ref<IMFSample> sample;Ref<IMFMediaBuffer> input;
  OK(MFCreateSample(sample.out()));OK(MFCreateMemoryBuffer(n,input.out()));
  BYTE *p=nullptr;OK(input->Lock(&p,nullptr,nullptr));memcpy(p,src,n);input->Unlock();input->SetCurrentLength(n);
  sample->AddBuffer(input.p);sample->SetSampleTime(pts);sample->SetSampleDuration(166667);pts+=166667;
  OK(dec->ProcessInput(0,sample.p,0));
  for(int i=0;i<12;i++){
   if(!gpu&&(!scratch.p||!buf.p)){
    clearScratch();
    OK(MFCreateSample(scratch.out()));OK(MFCreateAlignedMemoryBuffer(size,MF_16_BYTE_ALIGNMENT,buf.out()));OK(scratch->AddBuffer(buf.p));
   }
   if(!gpu){OK(buf->SetCurrentLength(0));}
   MFT_OUTPUT_DATA_BUFFER out={};out.pSample=scratch.p;DWORD flags=0;
   HRESULT hr=dec->ProcessOutput(0,1,&out,&flags);
   Ref<IMFSample> surface;if(gpu)surface.p=out.pSample;
   if(out.pEvents)out.pEvents->Release();
   if(hr==MF_E_TRANSFORM_NEED_MORE_INPUT)return true;
   if(hr==MF_E_TRANSFORM_STREAM_CHANGE){if(!output())return false;continue;}
   OK(hr);
   // Only skip conversion of decoded frames. H.264 references are always decoded.
   if(newer()){bypass++;InterlockedIncrement(&skipped);InterlockedIncrement(&decoded);continue;}
   bypass=0;
   if(gpu){
    if(!surface.p)return false;
    LONGLONG outputTime=-1;long long sent=0;
    if(SUCCEEDED(surface->GetSampleTime(&outputTime))&&outputTime>=0&&outputTime<pts&&pts-outputTime<=128*166667&&outputTime%166667==0)
     sent=times[(outputTime/166667)%128];
    if(!graphics.present(surface.p,sent))return false;
    continue;
   }
   DWORD used=0;OK(buf->Lock(&p,nullptr,&used));
   if(used<DWORD(pitch*H*3/2)){buf->Unlock();return false;}
   LONGLONG outputTime=-1;long long sent=0;
   if(SUCCEEDED(scratch->GetSampleTime(&outputTime))&&outputTime>=0&&outputTime<pts&&pts-outputTime<=128*166667&&outputTime%166667==0)
    sent=times[(outputTime/166667)%128];
   paintNV(p,pitch,sent);buf->Unlock();
  }return false;
 }
};
static bool readall(SOCKET s,BYTE *p,int n,LONG g){
 while(n>0&&generation==g){int k=recv(s,(char*)p,n,0);if(k<1)return false;n-=k;p+=k;}return n==0&&generation==g;
}
#include "direct.h" 
static int stream(SOCKET s,LONG g){
 // Use the paired PC's Tailscale source only. Do not change system routing.
 sockaddr_in local={}; local.sin_family=AF_INET;
 local.sin_addr=localTS;
 if(!local.sin_addr.s_addr||
    ::bind(s,(sockaddr*)&local,sizeof(local))==SOCKET_ERROR)return 8;
 DWORD timeout=6500;
 if(setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,(char*)&timeout,sizeof(timeout)))return 4;
 u_long nb=1;if(ioctlsocket(s,FIONBIO,&nb))return 4;
 stage(2);if(connect(s,(sockaddr*)&dest,sizeof(dest))!=0){
  if(WSAGetLastError()!=WSAEWOULDBLOCK)return 4;
  fd_set w,x;FD_ZERO(&w);FD_ZERO(&x);FD_SET(s,&w);FD_SET(s,&x);
  timeval tv={6,0};
  if(select(0,NULL,&w,&x,&tv)<=0||FD_ISSET(s,&x)||!FD_ISSET(s,&w))return 4;
  int err=0,len=sizeof(err);
  if(getsockopt(s,SOL_SOCKET,SO_ERROR,(char*)&err,&len)||err)return 4;
 }
 nb=0;if(ioctlsocket(s,FIONBIO,&nb))return 4;
 stage(3);BYTE challenge[34],mac[32];if(!readall(s,challenge,32,g))return 9;
 Udp udp;
 bool fast=!manualTCP&&GetTickCount64()>=noUDP&&udp.setup(s,challenge);
 transport=fast?2:1;challenge[32]=fast?85:84;challenge[33]=49;
 BCRYPT_ALG_HANDLE alg;
 if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,NULL,BCRYPT_ALG_HANDLE_HMAC_FLAG)!=0)return 10;
 NTSTATUS result=BCryptHash(alg,secret,32,challenge,34,mac,32);BCryptCloseAlgorithmProvider(alg,0);
 if(result!=0||send(s,(char*)mac,32,0)!=32)return 10;
 stage(4);Video video;
 video.gpu=!manualCPU&&!gpuFailed&&!testing;
 if(!fast)video.sock=s;
 if(!video.init()){if(video.gpu)gpuFailed=1;return 6;}
 static BYTE data[8*1024*1024];
 bool resync=false;
 BYTE headers[4096];DWORD headerSize=0;
 stage(5);DWORD start=GetTickCount();bool seen=false;
 while(generation==g){
  DWORD n;
  if(fast){
   if(!udp.readFrame(s,g,data,n,resync,start)){
    if(generation==g)noUDP=GetTickCount64()+120000;
    return 4;
   }
  }else{if(!readall(s,(BYTE*)&n,4,g))return seen?4:7;n=ntohl(n);}
  if(testing&&seen&&GetTickCount()-start>=12000)return 0;
  if(n>sizeof(data))return 4;
  if(n){
   if(!fast&&!readall(s,data,n,g))return 4;
   stage(6);InterlockedExchangeAdd(&received,n);InterlockedIncrement(&units);
   // Mac sends SPS + PPS at every random access point. Keep changed parameter sets.
   bool key=n>5 && (data[4]&31)==7;
   if(resync&&!key){if(GetTickCount()-start>7000)return 6;continue;}
   DWORD skip=0;
   if(key){
    for(DWORD k=5;k+4<n&&k<sizeof(headers);k++){
     if(data[k]||data[k+1]||data[k+2]||data[k+3]!=1)continue;
     int type=data[k+4]&31;
     if(type==8)continue;
     if(headerSize==k&&!memcmp(headers,data,k))skip=k;
     else {headerSize=k;memcpy(headers,data,k);}
     break;
    }
   }
   if(resync||!video.push(data+skip,n-skip)){
    if(video.gpu&&!resync){gpuFailed=1;return 6;}
    if(!key){if(fast)send(s,"K",1,0);if(!resync)start=GetTickCount();resync=true;continue;}
    InterlockedIncrement(&recoveries);
    if(!video.reset()||!video.push(data,n)){if(video.gpu)gpuFailed=1;return 6;}
    resync=false;
   }
   if(testing&&decoded>0){stage(7);
    if(GetTickCount()-start>=12000)return 0;
    seen=true;
   }
   if(phase>=7&&generation==g){stage(7);InterlockedExchange(&ready,g);seen=true;}
  }
  if(!seen&&GetTickCount()-start>3500){if(video.gpu&&units>4)gpuFailed=1;return 7;}
 }
 return 0;
}
static DWORD WINAPI reader(void *v){
 SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_ABOVE_NORMAL);
 LONG g=(LONG)(LONG_PTR)v;CoInitializeEx(NULL,COINIT_MULTITHREADED);
 SOCKET s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
 int result=s==INVALID_SOCKET?4:stream(s,g);
 closesocket(s);CoUninitialize();
 if(generation==g){if(result)InterlockedExchange(&failCode,result);InterlockedExchange(&problem,result);InterlockedExchange(&ready,0);}
 InterlockedExchange(&worker,0);return 0;
}
static DWORD retry;
static void hide(){
 policy=Policy{};clipToolbar(0);
 if(target){elapsed=GetTickCount64()-started;InterlockedIncrement(&generation);target=NULL;}
 ShowWindow(layer,SW_HIDE);InterlockedExchange(&ready,0);retry=0;
}
static void tick(){
 HWND h=GetForegroundWindow();RECT r;
 BOOL app=!paused&&isApp(h,FALSE);
 if(!app||!full(h,&r)){
  ShowWindow(layer,SW_HIDE);
  if(paused||!target||!IsWindow(target)||GetTickCount64()>=until)hide();
  status(paused?2:app?5:0);return;
 }
 if(!permitted()){hide();status(paused?2:0);return;}
 until=GetTickCount64()+2500;
 if(!target){problem=0;started=GetTickCount64();}
 target=h;bounds=r;
 if(worker&&(renderW!=r.right-r.left||renderH!=r.bottom-r.top)){hide();return;}
 if(!worker&&(!retry||(LONG)(GetTickCount()-retry)>=0)){
  retry=GetTickCount()+2000;
  renderW=r.right-r.left;renderH=r.bottom-r.top;repairsTotal=lossTotal=0;
  shown=0;gpuCount=gpuTime=gpuMax=0;
  wcscpy(localTime,L"等待接收端计时");totalLocal=0;localCount=peakLocal=0;
  attempts++;skipped=0;units=0;recoveries=0;hrCode=0;drawn=0;started=GetTickCount64();phase=1;problem=0;
  wcscpy(metrics,L"等待本次视频统计");wcscpy(timing,L"等候全屏统计");
  InterlockedIncrement(&generation);InterlockedExchange(&dirty,0);
  InterlockedExchange(&worker,1);
  HANDLE t=CreateThread(NULL,0,reader,(void*)(LONG_PTR)generation,0,NULL);
  if(t)CloseHandle(t);else {worker=0;problem=failCode=11;}
 }
 if(ready!=generation||!worker){ShowWindow(layer,SW_HIDE);status(problem?problem:3);return;}
 if(revealUU()){if(IsWindowVisible(layer))ShowWindow(layer,SW_HIDE);status(1);return;}
 int w=r.right-r.left,y=r.bottom-r.top;
 if(!IsWindowVisible(layer)){
  SetWindowPos(layer,HWND_TOPMOST,r.left,r.top,w,y,SWP_NOACTIVATE|SWP_SHOWWINDOW);
  InterlockedExchange(&dirty,1);
 }
 status(1);
}
static void draw(){
 if(gpuMode)return;
 if(!dirty||!IsWindowVisible(layer)||ready!=generation)return;
 if(GetForegroundWindow()!=target){ShowWindow(layer,SW_HIDE);return;}
 InterlockedExchange(&dirty,0);
 int w=bounds.right-bounds.left,h=bounds.bottom-bounds.top;
 int dw=w<h*16/9?w:h*16/9,dh=h<w*9/16?h:w*9/16;
 BITMAPINFO b={};b.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);b.bmiHeader.biWidth=W;b.bmiHeader.biHeight=-H;
 b.bmiHeader.biPlanes=1;b.bmiHeader.biBitCount=32;b.bmiHeader.biCompression=BI_RGB;
 HDC dc=GetDC(layer);
 long long t=nowTicks();
 AcquireSRWLockExclusive(&guard);reading=front;int slot=reading;long long in=arrival[slot];ReleaseSRWLockExclusive(&guard);
 int ok=StretchDIBits(dc,(w-dw)/2,(h-dh)/2,dw,dh,0,0,W,H,image[slot],&b,DIB_RGB_COLORS,SRCCOPY);
 AcquireSRWLockExclusive(&guard);reading=-1;ReleaseSRWLockExclusive(&guard);
 ReleaseDC(layer,dc);drawUs+=micros(t);
 if(in){LONG us=micros(in);if(us>=0&&us<10000000){localCount++;totalLocal+=us;if(us>peakLocal)peakLocal=us;}}
 if(!ok||ok==GDI_ERROR){failCode=6;hide();paused=TRUE;status(6);}else {shown++;drawn++;stage(8);}
}
struct Picker { HMENU menu; HWND items[96]; DWORD pids[96]; int count; };
static BOOL CALLBACK candidate(HWND w,LPARAM context){
 Picker &p=*(Picker*)context;
 if(p.count>=96||w==layer||!IsWindowVisible(w)||w==GetShellWindow())return TRUE;
 DWORD pid=0;GetWindowThreadProcessId(w,&pid);
 if(!pid||pid==GetCurrentProcessId())return TRUE;
 WCHAR title[90]={},path[1024]={},label[280]={};DWORD n=1024;
 HANDLE proc=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
 if(!proc)return TRUE;
 BOOL ok=QueryFullProcessImageNameW(proc,0,path,&n);CloseHandle(proc);
 if(!ok||desktopTool(path))return TRUE;
 GetWindowTextW(w,title,90);
 if(!title[0]&&(GetWindowLongPtrW(w,GWL_EXSTYLE)&WS_EX_TOOLWINDOW))return TRUE;
 WCHAR *name=wcsrchr(path,L'\\');name=name?name+1:path;
 RECT r;
 swprintf(label,280,L"%ls%.*ls  ·  %ls",(!IsIconic(w)&&full(w,&r))?L"[全屏] ":L"",120,name,title[0]?title:L"无标题");
 for(WCHAR *c=label;*c;c++)if(*c==L'&'||*c==L'\t')*c=L' ';
 int ix=p.count;
 if(AppendMenuW(p.menu,MF_STRING,100+ix,label)){p.items[ix]=w;p.pids[ix]=pid;p.count++;}
 return TRUE;
}
static void selectUU(HWND h,DWORD expected=0){
 WCHAR path[1024]={},question[1420]={};
 DWORD pid=0,n=1024;GetWindowThreadProcessId(h,&pid);
 if(expected&&pid!=expected){MessageBoxW(NULL,L"窗口已改变，请重新选择。",L"ScreenLink Auto",MB_TOPMOST);return;}
 HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
 if(!p){MessageBoxW(NULL,L"无法识别前台应用。请确保 UU 和本程序都以普通用户身份运行。",L"ScreenLink Auto",0);return;}
 BOOL ok=QueryFullProcessImageNameW(p,0,path,&n);CloseHandle(p);
 if(!ok||pid==GetCurrentProcessId()){MessageBoxW(NULL,L"无法读取窗口，请从托盘选择 UU 远程窗口。",L"ScreenLink Auto",MB_TOPMOST);return;}
 RECT screen;
 if(desktopTool(path)){MessageBoxW(NULL,L"这是桌面程序。请在 UU 远程画面内绑定。",L"ScreenLink Auto",MB_TOPMOST);return;}
 BOOL isFull=full(h,&screen);
 swprintf(question,1420,L"确认这是正在远控本机 Mac 的 UU 程序吗？\n\n%ls\n\n%ls\n以后此程序全屏在前台时，会自动请求该 Mac 的画面。仅在确认是 UU 远程时选“是”。",path,isFull?L"已识别全屏。":L"目前未全屏，保存后请在 UU 工具栏开启全屏。");
 if(MessageBoxW(NULL,question,L"绑定 UU 远程 · ScreenLink Auto",MB_YESNO|MB_DEFBUTTON2|MB_TOPMOST|MB_ICONQUESTION)!=IDYES)return;
 FILE *f=_wfopen(configFile,L"wb");
 if(!f){MessageBoxW(NULL,L"无法保存，请从用户安装目录运行。",L"ScreenLink Auto",0);return;}
 fwrite(path,sizeof(WCHAR),wcslen(path),f);fclose(f);
 wcscpy(selected,path);paused=FALSE;
 if(IsIconic(h))ShowWindow(h,SW_RESTORE);
 SetForegroundWindow(h);tick();
}
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM wp,LPARAM lp){
 if(trayRestart&&m==trayRestart){
  icon.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;Shell_NotifyIconW(NIM_ADD,&icon);return 0;
 }
 switch(m){
 case WM_NCHITTEST:return HTTRANSPARENT;
 case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
 case WM_APP+3:if(gpuMode&&ready==generation){if(!IsWindowVisible(layer))tick();stage(8);}return 0;
 case WM_APP+2:draw();return 0;
 case WM_TIMER:
  if(wp==2){
   if(target&&worker&&ready==generation&&GetForegroundWindow()==target){
    if(revealUU()){if(IsWindowVisible(layer))ShowWindow(layer,SW_HIDE);}
    else if(!IsWindowVisible(layer)){tick();draw();}else if(dirty)draw();
   }
  }else{tick();draw();report();}
  return 0;
 case WM_HOTKEY:if(wp==7){paused=!paused;if(!paused){guardState=0;lastOK=0;}tick();return 0;}if(wp==8){selectUU(GetForegroundWindow());return 0;} [[fallthrough]];case WM_CLOSE:DestroyWindow(h);return 0;
 case WM_DESTROY:KillTimer(h,1);KillTimer(h,2);hide();Shell_NotifyIconW(NIM_DELETE,&icon);UnregisterHotKey(h,7);UnregisterHotKey(h,8);UnregisterHotKey(h,9);PostQuitMessage(0);return 0;
 case WM_APP+1:
 if(lp==WM_LBUTTONDBLCLK){paused=!paused;if(!paused){guardState=0;lastOK=0;}tick();}
 if(lp==WM_RBUTTONUP){
  POINT pt;GetCursorPos(&pt);HMENU menu=CreatePopupMenu();
  AppendMenuW(menu,MF_STRING|MF_GRAYED,0,texts[state<0?0:state]);
  WCHAR info[200];
  AppendMenuW(menu,MF_GRAYED,0,guardState<0?L"直连未确认 · 已暂停，恢复时重试":L"保护开启 · 仅允许 Tailscale 直连");
  swprintf(info,200,L"%ls · %ls",transport==2?L"UDP + 纠错":transport==1?L"TCP":L"等待连接",gpuMode?L"DXGI 解码表面 + D3D11":gpuFailed?L"兼容绘制 · GPU 回退":manualCPU?L"兼容绘制":L"等待 GPU");
  AppendMenuW(menu,MF_GRAYED,0,info);
  swprintf(info,200,L"修复 %ld 包 · 丢失 %ld 帧 · 图形状态 %08lX",repairsTotal,lossTotal,(unsigned long)gpuReason);
  AppendMenuW(menu,MF_GRAYED,0,info);
  swprintf(info,200,L"v3.1.0 · 第 %lu 次 · %ls · %llu ms · 绘制 %lu 帧",attempts,steps[phase],target?GetTickCount64()-started:elapsed,drawn);
  AppendMenuW(menu,MF_STRING|MF_GRAYED,0,info);
  swprintf(info,200,L"接收 %ld 帧 · 解码重置 %ld 次 · HRESULT %08lX",units,recoveries,(unsigned long)hrCode);
  AppendMenuW(menu,MF_STRING|MF_GRAYED,0,info);
  if(failCode){swprintf(info,200,L"最近错误 %ld · %ls",failCode,texts[failCode]);AppendMenuW(menu,MF_STRING|MF_GRAYED,0,info);}
  AppendMenuW(menu,MF_STRING|MF_GRAYED,0,recent);
  AppendMenuW(menu,MF_STRING|MF_GRAYED,0,metrics);
  AppendMenuW(menu,MF_STRING|MF_GRAYED,0,timing);
  AppendMenuW(menu,MF_GRAYED,0,localTime);
  AppendMenuW(menu,MF_GRAYED,0,lowMode==2?L"低延迟请求 · 解码器已接受":lowMode==1?L"低延迟请求 · 属性已设置":L"低延迟请求 · 未确认");
  Picker picker={};picker.menu=CreatePopupMenu();
  EnumWindows(candidate,(LPARAM)&picker);
  if(!picker.count)AppendMenuW(picker.menu,MF_GRAYED,0,L"请先打开 UU 远程窗口");
  AppendMenuW(menu,MF_POPUP,(UINT_PTR)picker.menu,L"选择 UU 远程窗口");
  if(selected[0]){
   WCHAR *name=wcsrchr(selected,L'\\');
   swprintf(info,200,L"已绑定 · %.165ls",name?name+1:selected);
   AppendMenuW(menu,MF_GRAYED,0,info);
  }
  if(selected[0])AppendMenuW(menu,MF_STRING,3,L"清除手动绑定");
  swprintf(info,200,L"跳过过时画面 %ld 帧 · 移至顶边查看 UU 工具栏",skipped);
  AppendMenuW(menu,MF_GRAYED,0,info);
  AppendMenuW(menu,MF_STRING|(manualCPU?MF_CHECKED:0),5,L"兼容绘制 · 禁用 GPU 路径");
  AppendMenuW(menu,MF_STRING|(manualTCP?MF_CHECKED:0),6,L"兼容传输 · 仅 TCP");
  AppendMenuW(menu,MF_STRING|(adaptive?MF_CHECKED:0),4,L"操作优先 · 输入时暂用 UU 画面");
  AppendMenuW(menu,MF_STRING,1,quickKey?(paused?L"恢复高清   Ctrl+Alt+7":L"暂停高清   Ctrl+Alt+7"):(paused?L"恢复高清":L"暂停高清"));
  AppendMenuW(menu,MF_STRING,2,L"退出   Ctrl+Alt+9");
  SetForegroundWindow(h);int cmd=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,h,NULL);
  DestroyMenu(menu);if(cmd>=100&&cmd<100+picker.count)selectUU(picker.items[cmd-100],picker.pids[cmd-100]);else if(cmd==1){paused=!paused;if(!paused){guardState=0;lastOK=0;}tick();}else if(cmd==5){hide();manualCPU=!manualCPU;gpuFailed=gpuReason=0;}else if(cmd==6){hide();manualTCP=!manualTCP;noUDP=0;}else if(cmd==4){adaptive=!adaptive;tick();}else if(cmd==2)DestroyWindow(h);else if(cmd==3){DeleteFileW(configFile);selected[0]=0;}
 }return 0;
 }
 return DefWindowProcW(h,m,wp,lp);
}
static bool config(){
 WCHAR dir[MAX_PATH]={};if(!GetModuleFileNameW(NULL,dir,MAX_PATH))return false;
 WCHAR *last=wcsrchr(dir,L'\\');if(!last||last-dir>MAX_PATH-20)return false;
 wcscpy(last,L"\\pair.key");
 FILE *f=_wfopen(dir,L"rb");if(!f)return false;
 int n=fread(secret,1,32,f);fclose(f);if(n!=32)return false;
 wcscpy(last,L"\\mac.txt");f=_wfopen(dir,L"rb");if(!f)return false;
 char ip[64]={};n=fscanf(f,"%63s",ip);fclose(f);
 dest.sin_family=AF_INET;dest.sin_port=htons(48726);
 return n==1&&inet_pton(AF_INET,ip,&dest.sin_addr)==1&&(ntohl(dest.sin_addr.s_addr)&0xffc00000)==0x64400000;
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE prev,LPWSTR line,int show){
 QueryPerformanceFrequency(&frequency);
 HANDLE lock=CreateMutexW(NULL,FALSE,L"Local\\ScreenLinkAutoV2");
 if(!lock||GetLastError()==ERROR_ALREADY_EXISTS){MessageBoxW(NULL,L"已在运行，请查看系统托盘。",L"ScreenLink Auto",0);return 2;}
 WSADATA data;
 if(WSAStartup(MAKEWORD(2,2),&data)||!config()){MessageBoxW(NULL,L"请解压后运行 Install.cmd，选择已登录 Tailscale 的 Mac。",L"ScreenLink Auto",0);return 1;}
 if(!findTS()){MessageBoxW(NULL,L"请先连接 Tailscale，再启动 ScreenLink。",L"ScreenLink Auto",0);return 8;}
 if(FAILED(MFStartup(MF_VERSION))){MessageBoxW(NULL,L"请先安装 Windows 媒体功能包。",L"ScreenLink Auto",0);return 1;}
 if(!_wcsicmp(line,L"--check")){
  if(!directProbe())return 8;
  testing=true;
  CoInitializeEx(NULL,COINIT_MULTITHREADED);
  SOCKET s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
  ULONGLONG begin=GetTickCount64();
  int rc=s==INVALID_SOCKET?4:stream(s,0);
  if(s!=INVALID_SOCKET)closesocket(s);
  CoUninitialize();MFShutdown();WSACleanup();
  WCHAR msg[384];
  double seconds=(GetTickCount64()-begin)/1000.0;
  swprintf(msg,384,L"3.1.0 · %ls · %ls\n2560×1440 · %.1f 秒内解码 %ld 帧 · 平均 %.1f FPS\n此项仅测接收和解码，含连接时间。全屏绘制请看托盘。",rc?texts[rc]:L"持续接收测试完成",steps[phase],seconds,decoded,decoded/(seconds+0.00001));
  WCHAR extra[108];swprintf(extra,108,L"\n接收 %ld 帧 · 重置 %ld 次 · HRESULT %08lX",units,recoveries,(unsigned long)hrCode);
  wcscat(msg,extra);
  MessageBoxW(NULL,msg,L"ScreenLink · 接收测试",MB_OK|MB_TOPMOST);
  return rc;
 }
 if(!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))SetProcessDPIAware();
 WNDCLASSW c={};c.hInstance=instance;c.lpfnWndProc=proc;c.lpszClassName=L"ScreenLinkAuto";c.hbrBackground=(HBRUSH)GetStockObject(BLACK_BRUSH);
 RegisterClassW(&c);
 layer=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW|WS_EX_TOPMOST,c.lpszClassName,L"ScreenLink Auto",WS_POPUP,0,0,1,1,NULL,NULL,instance,NULL);
 if(!layer||!SetLayeredWindowAttributes(layer,0,255,LWA_ALPHA)||!RegisterHotKey(layer,9,MOD_ALT|MOD_CONTROL|MOD_NOREPEAT,'9')){
 MessageBoxW(NULL,L"请先退出旧版穿透工具，确保 Ctrl+Alt+9 可用。",L"ScreenLink Auto",MB_ICONWARNING);return 1;}
 setupFile();
 quickKey=RegisterHotKey(layer,7,MOD_ALT|MOD_CONTROL|MOD_NOREPEAT,'7');
 if(!RegisterHotKey(layer,8,MOD_ALT|MOD_CONTROL|MOD_NOREPEAT,'8'))MessageBoxW(NULL,L"Ctrl+Alt+8 被占用，自动识别仍然可用。",L"ScreenLink Auto",0);
 trayRestart=RegisterWindowMessageW(L"TaskbarCreated");
 icon.cbSize=sizeof(icon);icon.hWnd=layer;icon.uID=1;icon.uCallbackMessage=WM_APP+1;
 icon.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;icon.hIcon=LoadIconW(NULL,IDI_APPLICATION);
 wcscpy(icon.szTip,L"ScreenLink Auto");if(!Shell_NotifyIconW(NIM_ADD,&icon))return 1;
 icon.uFlags=NIF_INFO;wcscpy(icon.szInfoTitle,L"ScreenLink Auto 已就绪");
 wcscpy(icon.szInfo,L"触顶显示 UU 工具栏。右键托盘可开启操作优先。");Shell_NotifyIconW(NIM_MODIFY,&icon);
 SetTimer(layer,2,16,NULL);SetTimer(layer,1,100,NULL);MSG msg;while(GetMessageW(&msg,NULL,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
 CloseHandle(lock);return 0;
}
