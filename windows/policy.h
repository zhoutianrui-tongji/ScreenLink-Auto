struct Policy {
 using Time=unsigned long long;
 Time activeUntil=0,barUntil=0;
 bool bar=false;
 int band=0;
 void reveal(Time now,int y,int height,bool inside,bool down,bool action,bool adaptive){
  if(inside&&y>=0&&y<5){bar=true;band=height/8;}
  if(bar){
   if(inside&&y<height/3){
    if(y+32>band)band=height/3+32;
    barUntil=now+550;
   }else if(!down&&now>=barUntil){bar=false;band=0;}
  }
  if(adaptive&&!bar&&(down||action))activeUntil=now+380;
  if(!adaptive||bar)activeUntil=0;
 }
};
