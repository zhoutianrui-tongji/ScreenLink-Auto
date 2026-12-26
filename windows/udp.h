#include "wire.h"
static volatile LONG transport,repairsTotal,lossTotal;
static ULONGLONG noUDP;
static volatile LONG manualTCP;
struct Udp {
 SOCKET fd=INVALID_SOCKET;
 BYTE tag[8]={};
 Reassembly slots[32];
 unsigned next=1,highest=0,repairs=0,losses=0,burst=0;
 ULONGLONG lossWindow=0;
 ULONGLONG gap=0,last=0,begin=0,lastRequest=0,lastFeedback=0,lastLossAt=0;
 unsigned lastLossCount=0;int fbLevel=0;
 Udp(){for(auto &s:slots)s.group=4;}
 ~Udp(){if(fd!=INVALID_SOCKET)closesocket(fd);}
 bool setup(SOCKET tcp,const BYTE *challenge){
  sockaddr_in local={};int n=sizeof(local);
  if(getsockname(tcp,(sockaddr*)&local,&n))return false;
  fd=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
  if(fd==INVALID_SOCKET)return false;
  DWORD bytes=0;BOOL reportReset=FALSE;
  WSAIoctl(fd,_WSAIOW(IOC_VENDOR,12),&reportReset,sizeof(reportReset),nullptr,0,&bytes,nullptr,nullptr);
  int buf=4*1024*1024;setsockopt(fd,SOL_SOCKET,SO_RCVBUF,(char*)&buf,sizeof(buf));
  if(bind(fd,(sockaddr*)&local,sizeof(local))||connect(fd,(sockaddr*)&dest,sizeof(dest)))return false;
  memcpy(tag,challenge,8);
  begin=last=GetTickCount64();
  return send(fd,(const char*)tag,8,0)==8;
 }
 bool readFrame(SOCKET tcp,LONG g,BYTE *out,DWORD &size,bool &resync,DWORD &start){
  while(generation==g){
   auto now=GetTickCount64();
   if(now-lastFeedback>=1000){
    lastFeedback=now;
    unsigned d=losses-lastLossCount;lastLossCount=losses;
    if(d)lastLossAt=now;
    int want=d>=3?2:(d>=1?1:(fbLevel>0&&now-lastLossAt>=3000?0:fbLevel));
    if(want!=fbLevel){char fb=(char)want;if(send(tcp,&fb,1,0)!=1)return false;fbLevel=want;}
   }
   Reassembly &cur=slots[next%32];
   if(cur.id==next&&cur.complete()){
    size=cur.size;if(size)memcpy(out,cur.buf,size);
    cur.clear();next++;gap=0;return true;
   }
   if(now-last>1800||burst>=6||(resync&&GetTickCount()-start>1200))return false;
   if(highest>next){
    if(!gap)gap=now;
    if(highest-next>=4||now-gap>=12){
     if(!resync){start=GetTickCount();resync=true;}
     if(now-lastRequest>80){if(send(tcp,"K",1,0)!=1)return false;lastRequest=now;}
     if(now-lossWindow>3000){lossWindow=now;burst=0;}burst++;cur.clear();next++;lossTotal=++losses;gap=0;continue;
    }
   }
   fd_set f;FD_ZERO(&f);FD_SET(fd,&f);FD_SET(tcp,&f);
   timeval wait={0,gap?4000:50000};int r=select(0,&f,nullptr,nullptr,&wait);
   if(r<0||FD_ISSET(tcp,&f))return false;
   if(!r)continue;
   BYTE p[1200];int n=recv(fd,(char*)p,sizeof(p),0);
   if(n<0){if(WSAGetLastError()==WSAECONNRESET&&GetTickCount64()-begin<500)continue;return false;}
   if(n<20||memcmp(tag,p,8))continue;
   unsigned seq=Reassembly::num(p+8);
   if(seq<next)continue;
   if(seq-next>=32)return false;
   if(!slots[seq%32].put(p,n,repairs))continue;
   last=GetTickCount64();if(seq>highest)highest=seq;repairsTotal=repairs;
  }
  return false;
 }
};
