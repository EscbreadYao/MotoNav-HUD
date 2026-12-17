#pragma once
#include <stdint.h>
namespace FrostedControl {
constexpr int Radius=27,MaxRadius=36,Blur=3,Side=(MaxRadius+Blur)*2+1;
constexpr int ScratchPixels=Side*Side;
inline uint16_t blend(uint16_t under,uint16_t over,int alpha){
 const int inv=256-alpha;
 return uint16_t((((((under>>11)&31)*inv+((over>>11)&31)*alpha)>>8)<<11)
   |((((under>>5)&63)*inv+((over>>5)&63)*alpha)>>8)<<5
   |(((under&31)*inv+(over&31)*alpha)>>8));
}
// Small immutable snapshot prevents blur feedback while drawing the glass.
// Reuse one scratch tile across all buttons, with no allocation per frame.
inline void draw(uint16_t *fb,int width,int height,int cx,int cy,bool pressed,uint16_t *scratch,int radius=Radius){
 if(!fb||width<=0||height<=0)return;
 if(radius>MaxRadius)radius=MaxRadius;
 const int tileSide=(radius+Blur)*2+1;
 if(scratch)for(int y=0;y<tileSide;y++)for(int x=0;x<tileSide;x++){
  int sx=cx+x-tileSide/2,sy=cy+y-tileSide/2;
  sx=sx<0?0:sx>=width?width-1:sx;sy=sy<0?0:sy>=height?height-1:sy;
  scratch[y*tileSide+x]=fb[sy*width+sx];
 }
 for(int y=-radius;y<=radius;y++)for(int x=-radius;x<=radius;x++){
  const int d=x*x+y*y;if(d>radius*radius)continue;
  const int px=cx+x,py=cy+y;if(px<0||px>=width||py<0||py>=height)continue;
  const uint16_t original=fb[py*width+px];uint16_t blurred=original;
  if(scratch){
   const int at=(y+tileSide/2)*tileSide+x+tileSide/2;
   const uint16_t taps[]={scratch[at-Blur*tileSide-Blur],scratch[at-Blur*tileSide+Blur],
     scratch[at+Blur*tileSide-Blur],scratch[at+Blur*tileSide+Blur]};
   int r=((scratch[at]>>11)&31)*4,g=((scratch[at]>>5)&63)*4,b=(scratch[at]&31)*4;
   for(uint16_t c:taps){r+=(c>>11)&31;g+=(c>>5)&63;b+=c&31;}
   blurred=uint16_t(((r>>3)<<11)|((g>>3)<<5)|(b>>3));
  }
  uint16_t glass=blend(blurred,pressed?0x6e7b:0xad77,pressed?96:64);
  if(d>=(radius-1)*(radius-1)){
   const float t=float(radius)+0.45f-sqrtf(float(d));
   if(t<=0.0f)continue;
   if(t<1.0f)glass=blend(original,glass,int(t*256.0f));
  }
  fb[py*width+px]=glass;
 }
}
}
