#pragma once
#include <stdint.h>
#include <string.h>
#include "MusicLayout.h"
namespace VinylRefresh {
struct Rect { int x,y,w,h; };
// Even origin/extent, including a margin around the rotating label.
constexpr Rect Label{138,72,190,190};
constexpr Rect Time{106,410,254,22};
// Fits the existing 50,625-pixel snapshot; includes old/new metadata extents,
// the temporary favorite notice and time, without touching the record or dots.
constexpr Rect Bottom{52,300,362,132};
constexpr Rect Previous{20,220,78,78},Next{368,220,78,78},Favorite{368,220,78,78};
constexpr unsigned MaxPixels=225*225;
inline bool valid(Rect r,int side){return r.x>=0&&r.y>=0&&r.w>0&&r.h>0&&r.x+r.w<=side&&r.y+r.h<=side&&unsigned(r.w*r.h)<=MaxPixels;}
inline Rect physical(Rect r,int side,int rotation){
 switch(rotation&3){
  case 1:return {side-r.y-r.h,r.x,r.h,r.w};
  case 2:return {side-r.x-r.w,side-r.y-r.h,r.w,r.h};
  case 3:return {r.y,side-r.x-r.w,r.h,r.w};
  default:return r;
 }
}
// Pack the same pixels as the full-screen quarter-turn path, into an owned
// snapshot. No screen coordinates or framebuffer pointers change in the worker.
inline void pack(uint16_t *dst,const uint16_t *src,int side,Rect logical,int rotation){
 if((rotation&3)==0){for(int y=logical.y;y<logical.y+logical.h;++y){memcpy(dst,src+y*side+logical.x,size_t(logical.w)*2);dst+=logical.w;}return;}
 Rect p=physical(logical,side,rotation);
 for(int y=p.y;y<p.y+p.h;++y)for(int x=p.x;x<p.x+p.w;++x){
  int sx=x,sy=y;
  switch(rotation&3){case 1:sx=y;sy=side-1-x;break;case 2:sx=side-1-x;sy=side-1-y;break;case 3:sx=side-1-y;sy=x;break;}
  *dst++=src[sy*side+sx];
 }
}
inline void copy(uint16_t *dst,const uint16_t *src,int side,Rect r){
 if(dst==src)return;
 for(int y=r.y;y<r.y+r.h;++y)memcpy(dst+y*side+r.x,src+y*side+r.x,size_t(r.w)*sizeof(uint16_t));
}
struct FrameClock {
 static constexpr uint32_t Period=33;
 uint32_t next=0;bool armed=false;
 void reset(){armed=false;}
 bool due(uint32_t now)const{return !armed||int32_t(now-next)>=0;}
 void full(uint32_t now){armed=true;next=now+Period;}
 void presented(uint32_t now){
  if(!armed){full(now);return;}
  if(int32_t(now-next)>=0)next+=((now-next)/Period+1)*Period;
 }
};
}
