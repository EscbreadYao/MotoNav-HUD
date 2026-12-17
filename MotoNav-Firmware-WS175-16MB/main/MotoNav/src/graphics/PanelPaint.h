#pragma once
// Masks exported at panel size from the approved canvas. Runs encode 4-bit coverage.
namespace PanelPaint {
struct Mask {
  const uint8_t *bits;
  uint16_t length;
  uint8_t width, height;
  int8_t x, y;
  float advance;
};
struct Face { const Mask *glyphs; const char *set; };
struct Color { float r,g,b; };
static Color rgb(uint32_t hex){return {float(hex>>16),float((hex>>8)&255),float(hex&255)};}
static Color mix(Color a,Color b,float t){
  return {a.r+(b.r-a.r)*t,a.g+(b.g-a.g)*t,a.b+(b.b-a.b)*t};
}
static uint16_t packed(Color color,int x,int y){
  static constexpr uint8_t dither[16]={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
  const float offset=(dither[(y&3)*4+(x&3)]-.5f-7.f)/16.f;
  const int r=max(0,min(31,int(color.r*(31.f/255)+offset+.5f)));
  const int g=max(0,min(63,int(color.g*(63.f/255)+offset+.5f)));
  const int b=max(0,min(31,int(color.b*(31.f/255)+offset+.5f)));
  return (r<<11)|(g<<5)|b;
}
static float radial(float x,float y,float dx,float dy,float inner,float outer){
  const float dr=outer-inner, a=dr*dr-dx*dx-dy*dy;
  const float b=inner*dr+x*dx+y*dy;
  const float c=x*x+y*y-inner*inner;
  if(c<=0)return 0;
  return min(1.f,(-b+sqrtf(b*b+a*c))/a);
}
template<class Pixel>
static void coverage(const Mask &mask,Pixel pixel){
  unsigned p=0;
  for(unsigned i=0;i<mask.length;i++){
    const uint8_t code=pgm_read_byte(mask.bits+i);
    const unsigned length=code>=128?(code&7)+1:(code&63)+1;
    if(code<64){p+=length;continue;}
    const int alpha=code<128?255:((code-128)>>3)*17;
    for(unsigned j=0;j<length;j++,p++)pixel(p%mask.width,p/mask.width,alpha);
  }
}
static void draw(const Mask &mask,int x,int y,uint16_t ink){
  coverage(mask,[&](int sx,int sy,int alpha){
    Classic::pixel(x+mask.x+sx,y+mask.y+sy,ink,alpha);
  });
}
static float width(const Face &face,const char *s){
  float w=0;
  for(;*s;s++){
    const char *index=strchr(face.set,*s);
    if(index)w+=face.glyphs[index-face.set].advance;
  }
  return w;
}
static void text(const Face &face,const char *s,int x,int y,uint16_t ink,int maxWidth=466){
  const float w=width(face,s);
  if(w<=0)return;
  const float scale=min(1.f,maxWidth/w);
  float pen=x-w*scale*.5f;
  for(;*s;s++){
    const char *index=strchr(face.set,*s);
    if(!index)continue;
    const auto &glyph=face.glyphs[index-face.set];
    if(!glyph.width){pen+=glyph.advance*scale;continue;}
    if(scale>=1)draw(glyph,lroundf(pen),y,ink);
    else {
      // Long caller numbers only need slight horizontal compression.
      // Average contributing columns instead of dropping edge coverage.
      uint16_t sums[40][32]={};
      const int left=lroundf(pen+glyph.x*scale);
      const int right=lroundf(pen+(glyph.x+glyph.width)*scale);
      if(glyph.height<=40&&right-left<=32){
        coverage(glyph,[&](int sx,int sy,int alpha){
          const float at=pen+(glyph.x+sx)*scale-left+.5f;
          const int first=int(floorf(at));
          for(int j=first;j<=first+1;j++)if(j>=0&&j<right-left)
            sums[sy][j]+=int(alpha*max(0.f,min(float(j+1),at+scale)-max(float(j),at)));
        });
        for(int row=0;row<glyph.height;row++)for(int col=0;col<right-left;col++)
          Classic::pixel(left+col,y+glyph.y+row,ink,min(255,int(sums[row][col])));
      }
    }
    pen+=glyph.advance*scale;
  }
}
}
#include "../resources/PanelMasks.h"
