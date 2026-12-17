#pragma once
// Modal controls own only their gesture. Real strokes return to the existing page router.
static inline void dragTouchBegin(uint32_t) {}
int musicTouchKind=0;
uint32_t musicTouchAt=0;
int musicTouchX=0,musicTouchY=0;
bool musicSpecialTouch(bool down,int rawX,int rawY,uint32_t now){
 if(callOn||pairOn||fxOn||buttonOverlayActive()){
  musicTouchKind=0;musicVolumeDragging=false;return false;
 }
 float dx=rawX-CX,dy=rawY-CX;touchVectorToCanvas(dx,dy);
 int x=lroundf(CX+dx),y=lroundf(CX+dy);
 if(down){
  if(!touchDown){
   musicTouchKind=0;
   if(page==2&&musicLyricsEntryAt(x,y))musicTouchKind=2;
   else if(page==11&&LyricsReturnInput::hit(x,y))musicTouchKind=3;
   if(musicTouchKind){
    touchDown=true;touchX0=touchX1=rawX;touchY0=touchY1=rawY;touchHoldAt=musicTouchAt=now;
    musicTouchX=x;musicTouchY=y;dragTouchBegin(now);
   }
  }
  if(!musicTouchKind)return false;
  touchX1=rawX;touchY1=rawY;touchLastSeen=now;
  int distance=(x-musicTouchX)*(x-musicTouchX)+(y-musicTouchY)*(y-musicTouchY);
  int limit=24;
  if(distance>limit*limit){musicTouchKind=0;return false;}
  return true;
 }
 if(!musicTouchKind)return false;
 if(!touchDown||now-touchLastSeen<=80)return true;
 int kind=musicTouchKind;musicTouchKind=0;touchDown=false;touchHoldAt=0;
 if(now-musicTouchAt<1000){
  if(kind==2&&musicLyricsEntryAt(x,y)){openLyricsPage();drawLyricsPage();}
  if(kind==3&&LyricsReturnInput::hit(x,y))closeLyricsPage();
 }
 return true;
}
