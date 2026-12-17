#pragma once
#include <stdint.h>
namespace LyricsReturnInput {
constexpr int X=143,Y=365,Width=180,Height=56,Margin=18;
inline bool hit(int x,int y){
  return x>=X-Margin&&x<X+Width+Margin&&y>=Y-Margin&&y<Y+Height+Margin;
}
// A return-button press owns small movements before the page drag threshold.
// An intentional stroke releases ownership permanently, preserving swipe-back.
struct Tap {
  bool active=false;
  int x=0,y=0,lastX=0,lastY=0;
  uint32_t began=0;
  void reset(){active=false;}
  void begin(bool eligible,uint32_t at,int px,int py){
    active=eligible&&hit(px,py);x=lastX=px;y=lastY=py;began=at;
  }
  void move(int px,int py){
    lastX=px;lastY=py;
    const int dx=px-x,dy=py-y;
    if(dx*dx+dy*dy>48*48)active=false;
  }
  bool finish(uint32_t at){
    const bool tapped=active&&uint32_t(at-began)<1000&&hit(lastX,lastY);
    reset();return tapped;
  }
};
}
