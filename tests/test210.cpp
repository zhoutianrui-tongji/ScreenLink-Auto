#include <initializer_list>
#include "policy.h"
#include <cassert>
int main(){
 for(int h:{720,1080,1440,2160}){
  Policy p;
  p.reveal(100,50,h,true,false,true,false);assert(!p.bar&&!p.activeUntil);
  p.reveal(110,1,h,true,false,false,false);assert(p.bar&&p.band==h/8);
  p.reveal(120,h/8,h,true,true,true,true);assert(p.bar&&p.band>h/3&&!p.activeUntil);
  p.reveal(200,h/2,h,true,false,false,false);assert(p.bar);
  p.reveal(800,h/2,h,true,false,false,false);assert(!p.bar&&!p.band);
  p.reveal(900,h/2,h,true,false,true,true);assert(p.activeUntil==1280);
  p.reveal(910,h/2,h,true,false,false,false);assert(!p.activeUntil);
 }
}
