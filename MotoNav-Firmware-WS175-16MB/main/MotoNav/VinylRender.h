#pragma once
#include <stdint.h>
#include <math.h>
#include <string.h>
#include "MusicLayout.h"
namespace VinylRender {
// Keep the overall record size. A 36 px simulated vinyl rim leaves a larger
// label/cover while retaining a visible record surface.
constexpr int Side=180,DiscRadius=MusicLayout::DiscRadius,LabelRadius=MusicLayout::LabelRadius;
inline uint16_t dim(uint16_t c,unsigned k){
 return uint16_t(((((c>>11)&31)*k/255)<<11)|((((c>>5)&63)*k/255)<<5)|((c&31)*k/255));
}
inline uint16_t grey(int value){value=value<0?0:value>255?255:value;return uint16_t(((value>>3)<<11)|((value>>2)<<5)|(value>>3));}
inline uint16_t blend5(uint16_t a,uint16_t b,uint32_t w){
 const uint32_t inv=32u-w;
 const uint32_t sa=((uint32_t(a)&0x07E0u)<<16)|(uint32_t(a)&0xF81Fu);
 const uint32_t sb=((uint32_t(b)&0x07E0u)<<16)|(uint32_t(b)&0xF81Fu);
 const uint32_t m=((sa*inv+sb*w+0x00100010u)>>5)&0x07E0F81Fu;
 return uint16_t(m|(m>>16));
}
inline uint16_t sampleCoverBilinear(const uint16_t *cover,int u,int v){
 u-=32768;v-=32768;
 int x0=u>>16,y0=v>>16;
 uint32_t fx=uint32_t((u>>12)&15),fy=uint32_t((v>>12)&15);
 if(x0<0){x0=0;fx=0;}else if(x0>=Side-1){x0=Side-1;fx=0;}
 if(y0<0){y0=0;fy=0;}else if(y0>=Side-1){y0=Side-1;fy=0;}
 const int x1=x0+1<Side?x0+1:Side-1,y1=y0+1<Side?y0+1:Side-1;
 const uint16_t *r0=cover+y0*Side,*r1=cover+y1*Side;
 const uint16_t c00=r0[x0],c01=r0[x1],c10=r1[x0],c11=r1[x1];
 const uint32_t ifx=16u-fx,ify=16u-fy;
 const uint32_t w00=ifx*ify,w01=fx*ify,w10=ifx*fy,w11=fx*fy;
 const uint32_t r=((c00>>11)*w00+(c01>>11)*w01+(c10>>11)*w10+(c11>>11)*w11+128u)>>8;
 const uint32_t g=(((c00>>5)&63u)*w00+((c01>>5)&63u)*w01+((c10>>5)&63u)*w10+((c11>>5)&63u)*w11+128u)>>8;
 const uint32_t b=((c00&31u)*w00+(c01&31u)*w01+(c10&31u)*w10+(c11&31u)*w11+128u)>>8;
 return uint16_t((r<<11)|(g<<5)|b);
}
// Gentle separable [1, 6, 1]/8 anti-aliasing prefilter applied once per track change:
// suppresses Nyquist shimmering on sharp diagonal edges during 1:1 disc rotation while preserving crispness.
inline void prefilterCover(uint16_t *img){
 auto mix161=[](uint16_t a,uint16_t b,uint16_t c)->uint16_t{
  const uint32_t r=(((a>>11)&31u)+((b>>11)&31u)*6u+((c>>11)&31u)+4u)>>3;
  const uint32_t g=(((a>>5)&63u)+((b>>5)&63u)*6u+((c>>5)&63u)+4u)>>3;
  const uint32_t bl=((a&31u)+(b&31u)*6u+(c&31u)+4u)>>3;
  return uint16_t((r<<11)|(g<<5)|bl);
 };
 uint16_t line[Side];
 for(int y=0;y<Side;++y){
  uint16_t *row=img+y*Side;
  line[0]=row[0];line[Side-1]=row[Side-1];
  for(int x=1;x<Side-1;++x)line[x]=mix161(row[x-1],row[x],row[x+1]);
  memcpy(row,line,Side*sizeof(uint16_t));
 }
 for(int x=0;x<Side;++x){
  line[0]=img[x];line[Side-1]=img[(Side-1)*Side+x];
  for(int y=1;y<Side-1;++y)line[y]=mix161(img[(y-1)*Side+x],img[y*Side+x],img[(y+1)*Side+x]);
  for(int y=1;y<Side-1;++y)img[y*Side+x]=line[y];
 }
}
inline void background(const uint16_t *cover,uint16_t *out,int width,int height){
 if(!cover){
  const size_t total=size_t(width)*size_t(height);
  for(size_t i=0;i<total;++i)out[i]=0x0821;
  return;
 }
 // Bilinear smooth upscale from 180x180 to 466x466 (eliminates 3x3 nearest-neighbor blocks)
 // with subtle radial vignette so the foreground vinyl & text pop cleanly.
 const int stepU=(Side<<16)/width,stepV=(Side<<16)/height;
 const float invR=1.0f/float(width/2);
 for(int y=0;y<height;++y){
  const int v=y*stepV+(stepV>>1);
  const float dy=(float(y)-float(height)*0.5f)*invR;
  const float dy2=dy*dy;
  uint16_t *row=out+y*width;
  int u=stepU>>1;
  for(int x=0;x<width;++x,u+=stepU){
   const float dx=(float(x)-float(width)*0.5f)*invR;
   float r2=dx*dx+dy2;
   if(r2>1.0f)r2=1.0f;
   const unsigned k=unsigned(112.0f-36.0f*r2);
   row[x]=dim(sampleCoverBilinear(cover,u,v),k);
  }
 }
}
inline uint16_t blend(uint16_t bg,uint16_t fg,int a){
 if(a<=0)return bg;if(a>=255)return fg;
 const int inv=255-a;
 return uint16_t((((((bg>>11)&31)*inv+((fg>>11)&31)*a+127)/255)<<11)
  |(((((bg>>5)&63)*inv+((fg>>5)&63)*a+127)/255)<<5)
  |((((bg&31)*inv+(fg&31)*a+127)/255)));
}
inline int covAlpha(float edge,float r){
 float t=edge+0.5f-r;
 if(t<=0.0f)return 0;if(t>=1.0f)return 255;
 return int(t*255.0f+0.5f);
}
inline uint16_t groove(int x,int y){
 const float radius=sqrtf(float(x*x+y*y));
 const float direction=atan2f(float(y),float(x));
 const float reflection=powf(fabsf(cosf(direction-0.65f)),14.0f);
 const float wave=0.5f+0.5f*cosf(radius*1.5707963f);
 float value=10.0f+reflection*29.0f+wave*7.5f;
 float rimDist=fabsf(radius-(float(DiscRadius)-1.0f));
 if(rimDist<1.4f){
  float rimK=1.0f-rimDist/1.4f;
  value=value*(1.0f-rimK)+52.0f*rimK;
 }
 return grey(int(value+0.5f));
}
// Grooves are static material; precompute once. Only the label is sampled each frame.
inline void discMaterial(uint16_t *out){
 const int diameter=DiscRadius*2+1;
 for(int y=-DiscRadius;y<=DiscRadius;++y)for(int x=-DiscRadius;x<=DiscRadius;++x)
  out[(y+DiscRadius)*diameter+x+DiscRadius]=groove(x,y);
}
inline uint16_t labelPixel(int dx,int u,int v,const uint16_t *cover){
 if(cover)return sampleCoverBilinear(cover,u,v);
 if(dx==0)return 0x167b;
 return uint16_t(0x126b+(dx>0?0x0821:0));
}
inline uint16_t applySpindle(uint16_t c,int distance){
 if(distance>=64)return c;
 const float r=sqrtf(float(distance));
 const int ringA=covAlpha(7.0f,r);
 if(ringA>0)c=blend(c,0xce79,ringA);
 const int holeA=covAlpha(5.0f,r);
 if(holeA>0)c=blend(c,0x0000,holeA);
 return c;
}
inline void disc(uint16_t *fb,int width,int height,int cx,int cy,const uint16_t *cover,const uint16_t *material,float angle){
 // Calculate source steps once per frame, then advance by addition. Avoid
 // two integer divisions and four multiplies for every label pixel.
 const int scale=65536,co=int(cosf(angle)*Side*scale/(2*LabelRadius)),si=int(sinf(angle)*Side*scale/(2*LabelRadius));
 const int diameter=DiscRadius*2+1;
 const int rOut=DiscRadius+1;
 const int lblInner2=(LabelRadius-1)*(LabelRadius-1),lblOuter2=(LabelRadius+1)*(LabelRadius+1);
 const int discInner2=(DiscRadius-1)*(DiscRadius-1);
 for(int dy=-rOut;dy<=rOut;++dy){
  int y=cy+dy;if(y<0||y>=height)continue;
  int span=int(sqrtf(float(rOut*rOut-dy*dy)));
  int u=(-span*co+dy*si)+Side/2*scale;
  int v=(span*si+dy*co)+Side/2*scale;
  for(int dx=-span;dx<=span;++dx){
   int srcU=u,srcV=v;u+=co;v-=si;
   int x=cx+dx;if(x<0||x>=width)continue;
   int distance=dx*dx+dy*dy;
   uint16_t c;
   if(distance<=lblInner2){
    c=labelPixel(dx,srcU,srcV,cover);
   }else if(distance<lblOuter2){
    uint16_t lCol=labelPixel(dx,srcU,srcV,cover);
    int mdx=dx<-DiscRadius?-DiscRadius:dx>DiscRadius?DiscRadius:dx;
    int mdy=dy<-DiscRadius?-DiscRadius:dy>DiscRadius?DiscRadius:dy;
    uint16_t gCol=material?material[(mdy+DiscRadius)*diameter+mdx+DiscRadius]:grey(18);
    c=blend(gCol,lCol,covAlpha(float(LabelRadius),sqrtf(float(distance))));
   }else{
    int mdx=dx<-DiscRadius?-DiscRadius:dx>DiscRadius?DiscRadius:dx;
    int mdy=dy<-DiscRadius?-DiscRadius:dy>DiscRadius?DiscRadius:dy;
    c=material?material[(mdy+DiscRadius)*diameter+mdx+DiscRadius]:grey(18);
   }
   c=applySpindle(c,distance);
   if(distance>=discInner2){
    int a=covAlpha(float(DiscRadius),sqrtf(float(distance)));
    if(a<=0)continue;
    if(a<255)c=blend(fb[y*width+x],c,a);
   }
   fb[y*width+x]=c;
  }
 }
}
// Pure motion touches only the rotating label + its 2px AA rim against static vinyl grooves.
// Its result is pixel-identical to disc() inside LabelRadius+1 (zero ghosting, smooth circular edge).
inline void label(uint16_t *fb,int width,int height,int cx,int cy,const uint16_t *cover,float angle,const uint16_t *material=nullptr){
 constexpr int rOut=LabelRadius+1;
 static int16_t spans[rOut*2+1];static bool ready=false;
 if(!ready){for(int dy=-rOut;dy<=rOut;++dy)spans[dy+rOut]=int(sqrtf(float(rOut*rOut-dy*dy)));ready=true;}
 const int scale=65536,co=int(cosf(angle)*Side*scale/(2*LabelRadius)),si=int(sinf(angle)*Side*scale/(2*LabelRadius));
 const int diameter=DiscRadius*2+1;
 const int lblInner2=(LabelRadius-1)*(LabelRadius-1),lblOuter2=(LabelRadius+1)*(LabelRadius+1);
 for(int dy=-rOut;dy<=rOut;++dy){
  int y=cy+dy;if(y<0||y>=height)continue;
  int span=spans[dy+rOut];
  int u=(-span*co+dy*si)+Side/2*scale,v=(span*si+dy*co)+Side/2*scale;
  for(int dx=-span;dx<=span;++dx,u+=co,v-=si){
   int x=cx+dx;if(x<0||x>=width)continue;
   int d=dx*dx+dy*dy;
   uint16_t c;
   if(d<=lblInner2){
    c=labelPixel(dx,u,v,cover);
   }else if(d<lblOuter2){
    uint16_t lCol=labelPixel(dx,u,v,cover);
    uint16_t gCol=material?material[(dy+DiscRadius)*diameter+dx+DiscRadius]:grey(18);
    c=blend(gCol,lCol,covAlpha(float(LabelRadius),sqrtf(float(d))));
   }else{
    continue;
   }
   fb[y*width+x]=applySpindle(c,d);
  }
 }
}
struct Tonearm { int pivotX,pivotY,elbowX,elbowY,tipX,tipY; };
inline Tonearm tonearm(bool playing){
 // Top-centre pivot and a rightward parked arm, matching the reference.
 // Playback stylus radius is 104 px: within the 76..112 px groove annulus.
 return playing?Tonearm{233,20,277,79,338,112}:Tonearm{233,20,298,66,375,86};
}
struct Motion {
 uint32_t at=0;float angle=0;bool running=false;
 void update(uint32_t now,bool play){
  if(running&&play){uint32_t elapsed=now-at;if(elapsed>100)elapsed=100;angle=fmodf(angle+elapsed*0.0005235988f,6.2831853f);}
  at=now;running=play;
 }
};
}
