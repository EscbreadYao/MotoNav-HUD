#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
namespace LyricsWire {
// Title row plus its visible hint. Artist and seek-bar areas stay separate.
// The title and hint are intentionally generous hit targets. The final point
// is checked after screen-rotation correction in TouchInput, so a small finger
// drift or a rotated display cannot turn a title tap into a page swipe.
inline bool titleAt(int x,int y){return (x>=24&&x<442&&y>=286&&y<354)||
  (x>=24&&x<442&&y>=374&&y<432);}
struct TitleTouch {
 bool active=false;int x=0,y=0;uint32_t at=0;
 void reset(){active=false;}
 void begin(bool eligible,uint32_t now,int px,int py){active=eligible;at=now;x=px;y=py;}
 void move(int px,int py){
  int dx=px-x,dy=py-y;
  if(dx*dx+dy*dy>72*72)active=false;
 }
 bool finish(uint32_t now){bool tap=active&&uint32_t(now-at)<1000;reset();return tap;}
};
struct State {
 bool wanted=false;uint32_t request=0,frame=0;int status=0;
 void begin(){if(++request==0)++request;wanted=true;frame=0;status=0;}
 void end(){wanted=false;frame=0;status=0;}
 bool header(const char*s){
  unsigned long r=0,f=0;unsigned st=0;int used=0;
  if(!s||sscanf(s,"#ALY,%lu,%lu,%u%n",&r,&f,&st,&used)!=3||s[used]||r>UINT32_MAX||f>UINT32_MAX||!f||st>8)return false;
  if(!wanted||r!=request)return false;
  if(frame&&int32_t(uint32_t(f)-frame)<=0)return false;
  frame=uint32_t(f);status=int(st);return true;
 }
 bool accepts(const uint8_t*d,size_t n)const {
  if(!wanted||status!=1||!frame||!d||n<15||d[0]!='Y'||d[5]!='B'||d[6]!=12)return false;
  uint32_t f=uint32_t(d[1])|(uint32_t(d[2])<<8)|(uint32_t(d[3])<<16)|(uint32_t(d[4])<<24);
  return f==frame;
 }
};
}
