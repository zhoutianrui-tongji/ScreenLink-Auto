#include <iphlpapi.h>
#include <netioapi.h>
static volatile LONG guardState,probeBusy;
static volatile LONG64 lastOK;
static in_addr localTS;
static bool findTS(){
 ULONG len=0;
 if(GetAdaptersAddresses(AF_INET,0,NULL,NULL,&len)!=ERROR_BUFFER_OVERFLOW)return false;
 auto list=(IP_ADAPTER_ADDRESSES*)malloc(len);if(!list)return false;
 int found=0;
 if(!GetAdaptersAddresses(AF_INET,0,NULL,list,&len)){
  for(auto a=list;a;a=a->Next){
   if(a->OperStatus!=IfOperStatusUp||(!wcsstr(a->Description,L"Tailscale")&&!wcsstr(a->FriendlyName,L"Tailscale")))continue;
   for(auto u=a->FirstUnicastAddress;u;u=u->Next){
    auto addr=((sockaddr_in*)u->Address.lpSockaddr)->sin_addr;
    if((ntohl(addr.s_addr)&0xffc00000)==0x64400000){localTS=addr;found++;}
   }
  }
 }
 free(list);return found==1;
}
static bool directProbe(){
 WCHAR root[MAX_PATH],exe[400],cmd[540];char ip[32];
 DWORD n=GetEnvironmentVariableW(L"ProgramFiles",root,MAX_PATH);
 if(!n||n>=MAX_PATH||!inet_ntop(AF_INET,&dest.sin_addr,ip,sizeof(ip)))return false;
 swprintf(exe,400,L"%ls\\Tailscale\\tailscale.exe",root);
 swprintf(cmd,540,L"\"%ls\" ping --c 1 --timeout 900ms %hs",exe,ip);
 SECURITY_ATTRIBUTES sa={sizeof(sa),NULL,TRUE};
 HANDLE rd,wr;if(!CreatePipe(&rd,&wr,&sa,0))return false;
 SetHandleInformation(rd,HANDLE_FLAG_INHERIT,0);
 STARTUPINFOW si={};si.cb=sizeof(si);si.dwFlags=STARTF_USESTDHANDLES;si.hStdOutput=si.hStdError=wr;
 PROCESS_INFORMATION pi={};
 BOOL ok=CreateProcessW(exe,cmd,NULL,NULL,TRUE,CREATE_NO_WINDOW,NULL,NULL,&si,&pi);
 CloseHandle(wr);if(!ok){CloseHandle(rd);return false;}
 DWORD code=1;
 if(WaitForSingleObject(pi.hProcess,2500)==WAIT_OBJECT_0)GetExitCodeProcess(pi.hProcess,&code);
 else TerminateProcess(pi.hProcess,1);
 CloseHandle(pi.hThread);CloseHandle(pi.hProcess);
 char buf[4096]={};DWORD got=0;
 ok=code==0&&PeekNamedPipe(rd,NULL,0,NULL,&got,NULL)&&got>0&&got<sizeof(buf)&&ReadFile(rd,buf,got,&got,NULL);
 CloseHandle(rd);
 if(!ok||strstr(buf,"DERP"))return false;
 char *start=strstr(buf," via ");if(!start)return false;start+=5;
 char *end=strchr(start,':');if(!end||!strstr(end," in "))return false;*end=0;
 in_addr addr;DWORD idx;
 if(inet_pton(AF_INET,start,&addr)!=1||GetBestInterface(addr.s_addr,&idx))return false;
 MIB_IF_ROW2 row={};row.InterfaceIndex=idx;
 return !GetIfEntry2(&row)&&row.OperStatus==IfOperStatusUp&&row.InterfaceAndOperStatusFlags.HardwareInterface&&
  (row.Type==IF_TYPE_ETHERNET_CSMACD||row.Type==IF_TYPE_IEEE80211);
}
static DWORD WINAPI verifyDirect(void*){
 LONG64 begin=GetTickCount64();
 bool pass=directProbe();
 if(pass)InterlockedExchange64(&lastOK,begin);
 InterlockedExchange(&guardState,pass?1:-1);InterlockedExchange(&probeBusy,0);return 0;
}
static bool permitted(){
 static ULONGLONG nextProbe;
 ULONGLONG now=GetTickCount64();
 if(guardState==1&&now-lastOK>4000)guardState=-1;
 if(guardState<0){paused=TRUE;return false;}
 if(now>=nextProbe&&!InterlockedCompareExchange(&probeBusy,1,0)){
  nextProbe=now+1500;
  HANDLE h=CreateThread(NULL,0,verifyDirect,NULL,0,NULL);
  if(h)CloseHandle(h);else{probeBusy=0;guardState=-1;return false;}
 }
 return guardState==1&&now-lastOK<=4000;
}
