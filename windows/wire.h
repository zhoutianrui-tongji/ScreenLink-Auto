#pragma once
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
struct Reassembly {
 static constexpr unsigned M=1160,Max=8388608;
 uint32_t id=0,size=0,count=0,got=0;
 unsigned char *buf=nullptr,*parity=nullptr;
 unsigned char present[7240]={},fec[905]={};
 ~Reassembly(){clear();}
 void clear(){free(buf);free(parity);buf=parity=nullptr;id=size=count=got=0;}
 static uint32_t num(const unsigned char *p){return (uint32_t(p[0])<<24)|(uint32_t(p[1])<<16)|(uint32_t(p[2])<<8)|p[3];}
 bool complete()const{return id&&got==count;}
 bool put(const unsigned char *p,unsigned n,unsigned &repairs){
  if(n<20||n>M+20)return false;
  unsigned seq=num(p+8),len=num(p+12),ix=(p[16]<<8)|p[17];
  if(!seq||len>Max)return false;
  unsigned total=(len+M-1)/M,groups=(total+7)/8;
  bool extra=ix>=32768;unsigned group=extra?ix-32768:ix/8;
  if(!len){if(n!=20||ix)return false;}
  else if(extra?(group>=groups||n!=M+20):(ix>=total||n!=20+(ix==total-1?len-ix*M:M)))return false;
  if(seq!=id){
   clear();count=total;size=len;
   if(total){
    buf=(unsigned char*)calloc(total,M);parity=(unsigned char*)malloc(groups*M);
    if(!buf||!parity){clear();return false;}
    memset(present,0,total);memset(fec,0,groups);
   }
   id=seq;
  }
  if(len!=size)return false;
  if(complete())return true;
  if(extra){memcpy(parity+group*M,p+20,M);fec[group]=1;}
  else if(!present[ix]){memcpy(buf+ix*M,p+20,n-20);present[ix]=1;got++;}
  if(fec[group]){
   unsigned a=group*8,b=count<a+8?count:a+8,lost=b;
   for(unsigned i=a;i<b;i++)if(!present[i]){if(lost!=b)return true;lost=i;}
   if(lost!=b){
    auto d=buf+lost*M;memcpy(d,parity+group*M,M);
    for(unsigned i=a;i<b;i++)if(i!=lost)for(unsigned k=0;k<M;k++)d[k]^=buf[i*M+k];
    present[lost]=1;got++;repairs++;
   }
  }
  return true;
 }
};
