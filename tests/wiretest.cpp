#include "wire.h"
#include <assert.h>
#include <stdio.h>
int main(){
 Reassembly r;r.group=4;unsigned fixes=0,frames=0;
 unsigned char p[1180];
 while(fread(p,1,sizeof p,stdin)==sizeof p){
  unsigned n=(p[18]<<8)+p[19];assert(r.put(p,n,fixes));
  if(r.complete()){unsigned char b[4]={};memcpy(b,p+12,4);fwrite(b,1,4,stdout);if(r.size)fwrite(r.buf,1,r.size,stdout);r.clear();frames++;}
 }
 fprintf(stderr,"%u recovered, %u frames\n",fixes,frames);
}
