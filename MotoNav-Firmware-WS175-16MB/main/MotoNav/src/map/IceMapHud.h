#pragma once
#include "../graphics/ClassicDrawing.h"
#include "../resources/IceMapAssets.h"
#include "NavigationLayoutA.h"
#include "../graphics/PanelPaint.h"
#include "../resources/PanelR42Assets.h"
#include "../resources/RideLayoutAssets.h"
namespace IceMap {
struct Palette {uint16_t background,road,park,water,ink,muted,accent,track,passed;};
static Palette palette(bool night){
 return night?Palette{0,Classic::color(0x718391),Classic::color(0x0D1B15),Classic::color(0x0D1F2A),Classic::color(0xF2F4F6),Classic::color(0xA6B1BA),Classic::color(0x79DBF0),Classic::color(0x1C232A),Classic::color(0x39434B)}:
 Palette{Classic::color(0xECE7DD),Classic::color(0x81939C),Classic::color(0xCBDDB9),Classic::color(0xBCD8E4),Classic::color(0x14181C),Classic::color(0x505E66),Classic::color(0x00658C),Classic::color(0xD2CCBF),Classic::color(0xB3B6AE)};
}
struct Hud {
 int distance=-1,direction=-1,speed=-1,eta=-1,remaining=-1,lights=-1;
 int phaseSeconds=0,phaseStatus=0,laneCount=0,speedLimit=-1;
 int minuteOfDay=-1,minutesLeft=-1,battery=-1;
 float northX=0,northY=0;
 bool waitAtSignal=false,showNorth=false,batteryPulse=false;
 uint8_t laneAllowed[8]={},laneRecommended[8]={};
 float progress=-1;bool trip=false,guidance=false;
};
static void unitDistance(int m,char *n,size_t cap,const char *&u){
 u=m>=1000?"km":"m";
 if(m>=100000)snprintf(n,cap,"%d",m/1000);
 else if(m>=1000)snprintf(n,cap,"%.1f",m/1000.f);
 else snprintf(n,cap,"%d",max(0,m));
}
static void laneArrow(float x,float y,uint8_t flags,uint16_t c,float width=3.2f,float sx=1.f){
 auto line=[&](float a,float b,float d,float e){Classic::stroke(x+a*sx,y+b,x+d*sx,y+e,width,c);};
 if(flags&1){line(0,24,0,3);line(-5,8,0,3);line(0,3,5,8);}
 for(int side:{-1,1})if(flags&(side<0?2:4)){
  line(0,24,0,13);line(0,13,side*2,10);line(side*2,10,side*9,10);
  line(side*5,5,side*10,10);line(side*10,10,side*5,15);
 }
 for(int side:{-1,1})if(flags&(side<0?8:16)){
  line(0,24,0,7);line(0,7,side*3,4);line(side*3,4,side*8,4);line(side*8,4,side*10,7);line(side*10,7,side*10,17);
  line(side*14,13,side*10,17);line(side*10,17,side*6,13);
 }
}
struct ProgressPoint{float x,y;bool valid;};
static constexpr float rideArcStart=129.f,rideArcSweep=282.f,rideArcRadius=219.f;
static ProgressPoint progressPoint(float value,bool layoutA=false){
 if(!isfinite(value)||value<0)return {0,0,false};
 const float radius=layoutA?rideArcRadius:218.f;
 float angle=((layoutA?rideArcStart:135.f)+(layoutA?rideArcSweep:270.f)*fmaxf(0,fminf(1,value)))*PI/180;
 return {233+radius*cosf(angle),233+radius*sinf(angle),true};
}
struct RideArcPixel{uint32_t idx;uint16_t phase;uint8_t a;};
static void __attribute__((optimize("O3"))) drawProgressArc(const Hud &h,const Palette &p,bool layoutA){
 static RideArcPixel *rideArc=nullptr;
 static unsigned rideCount=0;
 static bool tried=false;
 if(layoutA&&!tried){
  tried=true;
  constexpr unsigned capacity=7200;
  rideArc=(RideArcPixel*)ps_malloc(capacity*sizeof(RideArcPixel));
  if(rideArc)for(int y=10;y<=455;y++)for(int x=10;x<=455;x++){
   const float dx=x+.5f-233,dy=y+.5f-233,squared=dx*dx+dy*dy;
   if(squared<215.7f*215.7f||squared>222.3f*222.3f)continue;
   const float alpha=3.3f-fabsf(sqrtf(squared)-rideArcRadius);
   float angle=atan2f(dy,dx)*180/PI-rideArcStart;
   if(angle<0)angle+=360;
   if(angle>rideArcSweep||rideCount>=capacity)continue;
   rideArc[rideCount++]={uint32_t(y)*466u+uint32_t(x),(uint16_t)lroundf(angle*1023/rideArcSweep),
    (uint8_t)lroundf(max(0.f,min(1.f,alpha))*255)};
  }
 }
 const int cut=!isfinite(h.progress)||h.progress<0?-1:int(fminf(1,h.progress)*1023);
 uint16_t *fb=gfx->getFramebuffer();
 const uint16_t accent=p.accent,track=p.track;
 if(layoutA&&rideArc&&fb){
  for(unsigned i=0;i<rideCount;i++){
   const auto &a=rideArc[i];
   const uint16_t col=a.phase<=cut?accent:track;
   if(a.a>=255)fb[a.idx]=col;
   else fb[a.idx]=blend565(fb[a.idx],col,a.a);
  }
 }else{
  Classic::prepareArc();
  const auto *arc=Classic::outerArc;
  const unsigned count=Classic::outerArcCount;
  if(fb){
   for(unsigned i=0;i<count;i++){
    const auto &a=arc[i];
    const uint16_t col=a.phase<=cut?accent:track;
    uint16_t &dst=fb[a.y*466+a.x];
    dst=a.a>=255?col:blend565(dst,col,a.a);
   }
  }else{
   for(unsigned i=0;i<count;i++){
    const auto &a=arc[i];Classic::pixel(a.x,a.y,a.phase<=cut?accent:track,a.a);
   }
  }
 }
 const auto point=progressPoint(h.progress,layoutA);
 if(point.valid)Classic::disc(point.x,point.y,layoutA?5.3f:6.5f,Classic::color(0xE5534B));
}
struct SpeedInkBounds {int left=999,top=999,right=-999,bottom=-999;};
static SpeedInkBounds speedInkBounds(const Classic::Face &face,const char *text);
static inline float hudClamp01(float v){return v<0.f?0.f:(v>1.f?1.f:v);}
static inline float hudSmooth01(float e0,float e1,float x){float t=hudClamp01((x-e0)/(e1-e0));return t*t*(3.f-2.f*t);}
static inline float hudSdSeg(float px,float py,float ax,float ay,float bx,float by){
 const float pax=px-ax,pay=py-ay,bax=bx-ax,bay=by-ay;
 const float h=hudClamp01((pax*bax+pay*bay)/(bax*bax+bay*bay+1e-6f));
 const float dx=pax-bax*h,dy=pay-bay*h;
 return sqrtf(dx*dx+dy*dy);
}
static void __attribute__((optimize("O3"))) smoothCapsule(float cx,float cy,float width,float height,uint16_t fill,uint16_t rim,int fillAlpha=255,int rimAlpha=255);
static void __attribute__((optimize("O3"))) capsule(int center,int y,int width,int height,uint16_t fill,uint16_t edge);
// Zero-sqrtf fast soft floating elevation shadow (~0.3 ms per gauge, smooth quadratic falloff!)
static void __attribute__((optimize("O3"))) drawSoftCircleShadow(float cx,float cy,float r,float oy,float spread,float maxAlpha){
 uint16_t *fb=gfx->getFramebuffer();if(!fb)return;
 const uint16_t shCol=Classic::color(0x040b0e);
 const float sy=cy+oy,rOuter=r+spread,rOuter2=rOuter*rOuter;
 const float rIn=r-1.5f,rIn2=rIn*rIn,rCore=r-2.f,rCore2=rCore*rCore;
 const float invSpan2=1.f/(rOuter2-rCore2);
 const int y0=max(0,(int)floorf(sy-rOuter)),y1=min(465,(int)ceilf(sy+rOuter));
 const int x0=max(0,(int)floorf(cx-rOuter)),x1=min(465,(int)ceilf(cx+rOuter));
 const float alpha255=maxAlpha*255.f;
 for(int y=y0;y<=y1;y++){
  const float dy=(y+.5f)-sy,dy2=dy*dy;
  if(dy2>=rOuter2)continue;
  uint16_t *row=fb+y*466;
  const float dyIn=(y+.5f)-cy,dyIn2=dyIn*dyIn;
  for(int x=x0;x<=x1;x++){
   const float dx=(x+.5f)-cx,d2=dx*dx+dy2;
   if(d2>=rOuter2)continue;
   if(dx*dx+dyIn2<rIn2)continue;
   const float t=(d2<=rCore2)?1.f:(rOuter2-d2)*invSpan2;
   const int a=(int)(t*t*alpha255);
   if(a>2)row[x]=blend565(row[x],shCol,min(255,a));
  }
 }
}
static void __attribute__((optimize("O3"))) shadowMask4(const Classic::Mask &m,int x0,int y0,uint16_t shCol,int alphaScale){
 uint16_t *fb=gfx->getFramebuffer();if(!fb||!m.bits||alphaScale<=0)return;
 const int bpr=(m.w+1)>>1;
 for(int ry=0;ry<m.h;ry++){
  const int py=y0+ry;if((unsigned)py>=466u)continue;
  uint16_t *row=fb+py*466;const uint8_t *src=m.bits+ry*bpr;
  for(int bx=0;bx<bpr;bx++){
   const uint8_t b=pgm_read_byte(src+bx);if(!b)continue;
   const int px=x0+(bx<<1);
   const uint8_t hi=b>>4;
   if(hi&&(unsigned)px<466u){const int a=(int(hi)*17*alphaScale)>>8;if(a>2)row[px]=blend565(row[px],shCol,a);}
   const uint8_t lo=b&15;
   if(lo&&((bx<<1)+1)<m.w&&(unsigned)(px+1)<466u){const int a=(int(lo)*17*alphaScale)>>8;if(a>2)row[px+1]=blend565(row[px+1],shCol,a);}
  }
 }
}
// VTX6.4 Enhanced 3D floating elevation (soft ambient drop shadow + crisp contact lift!)
static void floatMask(const Classic::Mask &m,int x0,int y0,uint16_t col,uint16_t,int shDy=3,int spread=1,int alpha=165){
 (void)spread;
 const uint16_t shCol=Classic::color(0x02070a);
 shadowMask4(m,x0+1,y0+shDy+2,shCol,(alpha*2)/3);
 shadowMask4(m,x0,y0+shDy,shCol,alpha);
 Classic::mask(m,x0,y0,col,col);
}
static void floatText(const Classic::Face &face,const char *s,float x,int baseline,uint16_t col,uint16_t,int shDy=3,int spread=1,int alpha=165){
 (void)spread;
 const uint16_t shCol=Classic::color(0x02070a);
 float pen=x;
 for(const char *c=s;*c;c++){
  const char *at=strchr(face.set,*c);if(!at)continue;
  const auto &g=face.g[at-face.set];
  const Classic::Mask gm{g.bits,g.w,g.h};
  const int gx=(int)lroundf(pen)+g.x,gy=baseline+g.y;
  shadowMask4(gm,gx+1,gy+shDy+2,shCol,(alpha*2)/3);
  shadowMask4(gm,gx,gy+shDy,shCol,alpha);
  pen+=g.advance;
 }
 Classic::text(face,s,x,baseline,col,col);
}
static void __attribute__((optimize("O3"))) fillTriAA(float x0,float y0,float x1,float y1,float x2,float y2,uint16_t col){
 uint16_t *fb=gfx->getFramebuffer();if(!fb)return;
 float area=(x1-x0)*(y2-y0)-(y1-y0)*(x2-x0);if(fabsf(area)<1e-3f)return;
 if(area<0.f){float tx=x1,ty=y1;x1=x2;y1=y2;x2=tx;y2=ty;}
 auto prep=[](float ax,float ay,float bx,float by,float &nx,float &ny){
  const float dx=bx-ax,dy=by-ay,invL=1.f/sqrtf(dx*dx+dy*dy+1e-6f);
  nx=-dy*invL;ny=dx*invL;
 };
 float n0x,n0y,n1x,n1y,n2x,n2y;
 prep(x0,y0,x1,y1,n0x,n0y);prep(x1,y1,x2,y2,n1x,n1y);prep(x2,y2,x0,y0,n2x,n2y);
 const int minX=max(0,(int)floorf(fminf(x0,fminf(x1,x2))-1.f)),maxX=min(465,(int)ceilf(fmaxf(x0,fmaxf(x1,x2))+1.f));
 const int minY=max(0,(int)floorf(fminf(y0,fminf(y1,y2))-1.f)),maxY=min(465,(int)ceilf(fmaxf(y0,fmaxf(y1,y2))+1.f));
 for(int y=minY;y<=maxY;y++){
  uint16_t *row=fb+y*466;const float py=y+.5f;
  float d0=(minX+.5f-x0)*n0x+(py-y0)*n0y;
  float d1=(minX+.5f-x1)*n1x+(py-y1)*n1y;
  float d2=(minX+.5f-x2)*n2x+(py-y2)*n2y;
  for(int x=minX;x<=maxX;x++,d0+=n0x,d1+=n1x,d2+=n2x){
   const float dMin=fminf(d0,fminf(d1,d2));
   if(dMin<=-0.6f)continue;
   const int a=(int)(fminf(1.f,(dMin+0.6f)*0.8333f)*255.f);
   row[x]=a>=254?col:blend565(row[x],col,a);
  }
 }
}
// Precision 3D Jeweled Motorcycle Compass Dial (PSRAM-cached sculpted bezel+dome + smooth outer SDF AA!)
static void drawJeweledCompass3D(float cx,float cy,float nx,float ny){
 constexpr float r=19.5f;
 constexpr int box=44,half=22;
 uint16_t *fb=gfx->getFramebuffer();if(!fb)return;
 drawSoftCircleShadow(cx,cy,r,3.0f,5.5f,0.38f);
 static uint16_t *dialCache=nullptr;
 static uint8_t *dialAlpha=nullptr;
 static int8_t dL[box],dR[box];
 static bool dialInit=false;
 if(!dialInit){
  dialInit=true;
  dialCache=(uint16_t*)ps_malloc(box*box*sizeof(uint16_t));
  dialAlpha=(uint8_t*)ps_malloc(box*box);
  const uint16_t bezelHi=Classic::color(0xc3dad6),bezelLo=Classic::color(0x3a5456);
  const uint16_t dialTop=Classic::color(0x1f393c),dialBot=Classic::color(0x0a1719);
  for(int j=0;j<box;j++){
   const float dy=(j-half)+.5f,gt=hudClamp01((dy+r)/(2.f*r));
   const uint16_t bezC=blend565(bezelHi,bezelLo,int(gt*255.f));
   int l=box,rg=-1;
   for(int i=0;i<box;i++){
    const float dx=(i-half)+.5f,d=sqrtf(dx*dx+dy*dy);
    const float cov=hudClamp01((r+0.65f-d)/1.25f);
    if(cov>0.005f){
     if(i<l)l=i;rg=i;
     const float dome=hudClamp01(((dx*0.25f+dy*0.85f)+r)/(2.f*r));
     const uint16_t faceC=blend565(dialTop,dialBot,int(dome*255.f));
     const float rimT=hudSmooth01(r-2.8f,r-1.6f,d);
     const uint16_t col=rimT<=0.01f?faceC:(rimT>=0.99f?bezC:blend565(faceC,bezC,int(rimT*255.f)));
     if(dialCache)dialCache[j*box+i]=col;
     if(dialAlpha)dialAlpha[j*box+i]=uint8_t(min(255,int(cov*255.f+0.5f)));
    }
   }
   dL[j]=(int8_t)l;dR[j]=(int8_t)rg;
  }
 }
 const int icx=(int)lroundf(cx),icy=(int)lroundf(cy);
 if(dialCache&&dialAlpha){
  for(int j=0;j<box;j++){
   const int py=icy-half+j;if((unsigned)py>=466u||dL[j]>dR[j])continue;
   uint16_t *dst=fb+py*466+(icx-half);
   const uint16_t *src=dialCache+j*box;
   const uint8_t *sa=dialAlpha+j*box;
   for(int i=dL[j];i<=dR[j];i++){
    const int px=icx-half+i;if((unsigned)px>=466u)continue;
    const uint8_t a=sa[i];
    dst[i]=a>=254?src[i]:blend565(dst[i],src[i],a);
   }
  }
 }
 const float rx=-ny,ry=nx;
 const uint16_t tickCol=Classic::color(0x6b8f91);
 for(int t=0;t<4;t++){
  const float ux=(t==0)?nx:(t==1?rx:(t==2?-nx:-rx));
  const float uy=(t==0)?ny:(t==1?ry:(t==2?-ny:-ry));
  Classic::stroke(cx+ux*13.4f,cy+uy*13.4f,cx+ux*15.4f,cy+uy*15.4f,1.3f,t==0?Classic::color(0xff7d73):tickCol);
 }
 const float tipNx=cx+nx*12.0f,tipNy=cy+ny*12.0f,tipSx=cx-nx*11.0f,tipSy=cy-ny*11.0f;
 const float midLx=cx-rx*3.8f,midLy=cy-ry*3.8f,midRx=cx+rx*3.8f,midRy=cy+ry*3.8f;
 fillTriAA(cx,cy,tipNx,tipNy,midLx,midLy,Classic::color(0xff6b61));
 fillTriAA(cx,cy,tipNx,tipNy,midRx,midRy,Classic::color(0xc9342c));
 fillTriAA(cx,cy,tipSx,tipSy,midLx,midLy,Classic::color(0xd8e6e6));
 fillTriAA(cx,cy,tipSx,tipSy,midRx,midRy,Classic::color(0x7e9698));
 Classic::disc(cx,cy,2.4f,Classic::color(0x283c3e));
 Classic::disc(cx,cy,1.5f,Classic::color(0xeef6f5));
 const float nyC=cy+r+9.0f;
 smoothCapsule(cx,nyC,21.f,14.f,Classic::color(0x112426),Classic::color(0x527475),235,220);
 Classic::stroke(cx-3.0f,nyC+3.4f,cx-3.0f,nyC-3.4f,1.4f,Classic::color(0xf0f7f5));
 Classic::stroke(cx-3.0f,nyC-3.4f,cx+3.0f,nyC+3.4f,1.4f,Classic::color(0xf0f7f5));
 Classic::stroke(cx+3.0f,nyC+3.4f,cx+3.0f,nyC-3.4f,1.4f,Classic::color(0xf0f7f5));
}
static void drawLimit(int limit,bool layoutA,int x,int y,bool compact=false){
 if(limit<=0)return;
 uint16_t *fb=gfx->getFramebuffer();
 if(layoutA&&fb&&compact){
  constexpr float r=23.5f;
  drawSoftCircleShadow(float(x),float(y),r,4.6f,8.4f,0.44f);
  const uint16_t redTop=Classic::color(0xef524a),redBot=Classic::color(0xc93029);
  const uint16_t faceTop=Classic::color(0xffffff),faceBot=Classic::color(0xeef4f3);
  for(int py=max(0,int(y-r-2));py<=min(465,int(y+r+2));py++){
   const float dy=(py+.5f)-y,gt=hudClamp01((dy+r)/(2.f*r));
   const uint16_t redC=blend565(redTop,redBot,int(gt*255.f));
   const uint16_t faceC=blend565(faceTop,faceBot,int(gt*255.f));
   uint16_t *row=fb+py*466;
   for(int px=max(0,int(x-r-2));px<=min(465,int(x+r+2));px++){
    const float dx=(px+.5f)-x,d=sqrtf(dx*dx+dy*dy);
    const float cov=hudClamp01((r+0.65f-d)/1.25f);
    if(cov<=0.005f)continue;
    const float ringT=hudSmooth01(r-4.6f,r-3.4f,d);
    const uint16_t col=ringT<=0.01f?faceC:(ringT>=0.99f?redC:blend565(faceC,redC,int(ringT*255.f)));
    const int a=int(cov*255.f+0.5f);
    row[px]=a>=254?col:blend565(row[px],col,a);
   }
  }
  char n[12];snprintf(n,sizeof(n),"%d",limit);
  const auto &face=limit>=100?Limit22:Limit26;
  const auto b=speedInkBounds(face,n);
  Classic::text(face,n,x-(b.left+b.right)*.5f,y-(b.top+b.bottom)*.5f,Classic::color(0x161b1f),Classic::color(0x161b1f));
  return;
 }
 if(layoutA&&fb){
  constexpr float r=float(NavigationLayoutA::LimitRadius);
  constexpr int box=64,half=32;
  drawSoftCircleShadow(float(x),float(y),r,4.8f,8.8f,0.46f);
  static uint16_t *limCache=nullptr;
  static uint8_t *limAlpha=nullptr;
  static int8_t lL[box],lR[box];
  static bool limInit=false;
  static int lastLim=-1;
  if(!limInit){
   limInit=true;
   limCache=(uint16_t*)ps_malloc(box*box*sizeof(uint16_t));
   limAlpha=(uint8_t*)ps_malloc(box*box);
   for(int j=0;j<box;j++){
    const float dy=(j-half)+.5f,dy2=dy*dy;
    int l=box,rg=-1;
    for(int i=0;i<box;i++){
     const float dx=(i-half)+.5f,d=sqrtf(dx*dx+dy2);
     const float cov=hudClamp01((r+0.65f-d)/1.25f);
     if(cov>0.005f){if(i<l)l=i;rg=i;if(limAlpha)limAlpha[j*box+i]=uint8_t(min(255,int(cov*255.f+0.5f)));}
     else if(limAlpha)limAlpha[j*box+i]=0;
    }
    lL[j]=(int8_t)l;lR[j]=(int8_t)rg;
   }
  }
  if(limCache&&limAlpha&&lastLim==limit){
   for(int j=0;j<box;j++){
    const int py=y-half+j;if((unsigned)py>=466u||lL[j]>lR[j])continue;
    uint16_t *dst=fb+py*466+(x-half);
    const uint16_t *src=limCache+j*box;
    const uint8_t *sa=limAlpha+j*box;
    for(int i=lL[j];i<=lR[j];i++){
     const int px=x-half+i;if((unsigned)px>=466u)continue;
     const uint8_t a=sa[i];
     dst[i]=a>=254?src[i]:blend565(dst[i],src[i],a);
    }
   }
   return;
  }
  const uint16_t redTop=Classic::color(0xef524a),redBot=Classic::color(0xc93029);
  const uint16_t faceTop=Classic::color(0xffffff),faceBot=Classic::color(0xeef4f3);
  for(int j=0;j<box;j++){
   const int py=y-half+j;if((unsigned)py>=466u||lL[j]>lR[j])continue;
   const float dy=(j-half)+.5f,gt=hudClamp01((dy+r)/(2.f*r));
   const uint16_t redC=blend565(redTop,redBot,int(gt*255.f));
   const uint16_t faceC=blend565(faceTop,faceBot,int(gt*255.f));
   uint16_t *row=fb+py*466;
   for(int i=lL[j];i<=lR[j];i++){
    const int px=x-half+i;if((unsigned)px>=466u)continue;
    const float dx=(i-half)+.5f,d=sqrtf(dx*dx+dy*dy);
    const float ringT=hudSmooth01(r-5.4f,r-4.1f,d);
    const float innerShade=hudSmooth01(r-7.0f,r-5.3f,d)*(1.f-ringT)*0.16f;
    const uint16_t innerC=innerShade>0.005f?blend565(faceC,Classic::color(0xb8c6c6),int(innerShade*255.f)):faceC;
    const uint16_t col=ringT<=0.01f?innerC:(ringT>=0.99f?redC:blend565(innerC,redC,int(ringT*255.f)));
    if(limCache)limCache[j*box+i]=col;
    const uint8_t a=limAlpha?limAlpha[j*box+i]:255;
    row[px]=a>=254?col:blend565(row[px],col,a);
   }
  }
  char n[12];snprintf(n,sizeof(n),"%d",limit);
  const auto &face=limit>=100?Limit26:Speed32;
  const auto b=speedInkBounds(face,n);
  Classic::text(face,n,x-(b.left+b.right)*.5f,y-(b.top+b.bottom)*.5f,Classic::color(0x161b1f),Classic::color(0x161b1f));
  if(limCache&&limAlpha){
   for(int j=0;j<box;j++){
    const int py=y-half+j;if((unsigned)py>=466u||lL[j]>lR[j])continue;
    for(int i=lL[j];i<=lR[j];i++){
     if(limAlpha[j*box+i]>=254)limCache[j*box+i]=fb[py*466+(x-half+i)];
    }
   }
   lastLim=limit;
  }
  return;
 }
 Classic::disc(x,y,layoutA?NavigationLayoutA::LimitRadius:23,Classic::color(0xE5534B));
 Classic::disc(x,y,layoutA?NavigationLayoutA::LimitRadius-3:19,0xffff);
 char n[12];snprintf(n,sizeof(n),"%d",limit);
 Classic::centered(layoutA&&limit>=100?Limit22:Limit26,n,x,y+9,Classic::color(0x14181C));
}
static bool validEta(int eta){return eta>=0&&eta/100<24&&eta%100<60;}
static void __attribute__((noinline)) glyphRim(const Classic::Mask &m,int x,int y,uint16_t rim){
 if(!rim)return;
 Classic::mask(m,x-1,y,rim,rim);
 Classic::mask(m,x+1,y,rim,rim);
 Classic::mask(m,x,y-1,rim,rim);
 Classic::mask(m,x,y+1,rim,rim);
}
static void __attribute__((noinline)) guideText(const Classic::Face &face,const char *text,float x,int y,uint16_t ink,uint16_t rim){
 if(rim){
  int left=lroundf(x);
  for(const char *s=text;*s;s++){
   const char *c=strchr(face.set,*s);
   if(!c)continue;
   const auto &g=face.g[c-face.set];
   glyphRim({g.bits,g.w,g.h},left+g.x,y+g.y,rim);
   left+=g.advance;
  }
 }
 Classic::text(face,text,x,y,ink,ink);
}
static void fadeFooter(const Hud &h,const Palette &p,uint16_t rim=0,bool floating=false){
 using namespace NavigationLayoutA;
 if(!h.trip)return;
 char minutes[8]={},distance[16]={};
 const char *unit="";
 if(h.minutesLeft>=0)snprintf(minutes,sizeof(minutes),"%d",min(h.minutesLeft,599));
 if(h.remaining>=0)unitDistance(h.remaining,distance,sizeof(distance),unit);
 constexpr int itemGap=4,separatorGap=23;
 const auto &number=RideLayoutAssets::FooterNumbers;
 const auto &minuteUnit=RideLayoutAssets::Minute;
 const auto &distanceUnit=*unit=='k'?RideLayoutAssets::Kilometre:RideLayoutAssets::Metre;
 const float timeW=*minutes?Classic::width(number,minutes)+itemGap+minuteUnit.advance:0;
 const float distanceW=Classic::width(number,distance);
 const float unitW=*distance?distanceUnit.advance+itemGap:0;
 const bool both=*minutes&&*distance;
 float x=233-(timeW+distanceW+unitW+(both?separatorGap:0))/2;
 const uint16_t hiInk=floating?Classic::color(0xffffff):p.ink;
 const uint16_t loInk=floating?Classic::color(0xe6f1ef):p.ink;
 const uint16_t hiMut=floating?Classic::color(0xd4e6e6):p.muted;
 const uint16_t loMut=floating?Classic::color(0xb2cbcc):p.muted;
 auto drawUnit=[&](const Classic::Glyph &glyph,float left){
  const Classic::Mask mask{glyph.bits,glyph.w,glyph.h};
  const int gx=lroundf(left)+glyph.x,gy=FooterBaseline+glyph.y;
  if(floating&&!rim){floatMask(mask,gx,gy,hiMut,loMut,2,1);return;}
  glyphRim(mask,gx,gy,rim);
  Classic::mask(mask,gx,gy,p.muted,p.muted);
 };
 if(*minutes||*distance){
  if(floating&&!rim){
   const float totalW=timeW+distanceW+unitW+(both?separatorGap:0);
   const float pillW=fminf(236.f,totalW+36.f);
   smoothCapsule(233.f,float(FooterBaseline-8),pillW,30.f,
                 Classic::color(0x091c20),Classic::color(0x3b6367),176,148);
  }else{
   gfx->fillRect(136,391,194,1,blend565(p.background,p.muted,40));
  }
 }
 if(*minutes){
  if(floating&&!rim)Classic::text(number,minutes,x,FooterBaseline,hiInk,hiInk);
  else guideText(number,minutes,x,FooterBaseline,p.ink,rim);
  drawUnit(minuteUnit,x+timeW-minuteUnit.advance);
  x+=timeW;
 }
 if(both){
  if(rim)Classic::disc(x+separatorGap*.5f,FooterBaseline-8,2.65f,rim);
  Classic::disc(x+separatorGap*.5f,FooterBaseline-8,floating?1.8f:1.65f,floating?Classic::color(0x88e0f3):hiMut);
  x+=separatorGap;
 }
 if(*distance){
  if(floating&&!rim)Classic::text(number,distance,x,FooterBaseline,hiInk,hiInk);
  else guideText(number,distance,x,FooterBaseline,p.ink,rim);
  drawUnit(distanceUnit,x+distanceW+itemGap);
 }
}
struct SignalColors{uint16_t rim,top,bottom,text;};
static SignalColors signalColors(int phase,bool night){
 if(phase==1)return {Classic::color(night?0xff756d:0xc84049),Classic::color(0x621f2a),
  Classic::color(0x280d14),Classic::color(night?0xff8178:0x882432)};
 if(phase==4)return {Classic::color(night?0x75eaae:0x298b66),Classic::color(0x225e47),
  Classic::color(0x0d2a21),Classic::color(night?0x83efb6:0x086044)};
 return {Classic::color(night?0xffbd5a:0xb47519),Classic::color(0x614015),
  Classic::color(0x27180b),Classic::color(night?0xffcb76:0x75470b)};
}
static void __attribute__((optimize("O3"))) signalDisc(int cx,int cy,int radius,const SignalColors &p){
 uint16_t *fb=gfx->getFramebuffer();
 const float r=float(radius);
 drawSoftCircleShadow(float(cx),float(cy),r,5.0f,9.2f,0.48f);
 const int y0=max(0,cy-radius-2),y1=min(465,cy+radius+2);
 const int x0=max(0,cx-radius-2),x1=min(465,cx+radius+2);
 for(int py=y0;py<=y1;py++){
  const float dy=(py+.5f)-cy;
  const float gt=hudClamp01((dy+r)/(2.f*r));
  const uint16_t fill=blend565(p.top,p.bottom,int(gt*255.f));
  uint16_t *dst=fb?fb+py*466:nullptr;
  for(int px=x0;px<=x1;px++){
   const float dx=(px+.5f)-cx,d=sqrtf(dx*dx+dy*dy);
   const float outerCov=hudClamp01((r+0.65f-d)/1.25f);
   if(outerCov<=0.005f)continue;
   const float rimT=hudSmooth01(r-3.0f,r-1.7f,d);
   const uint16_t col=rimT<=0.01f?fill:(rimT>=0.99f?p.rim:blend565(fill,p.rim,int(rimT*255.f)));
   const int a=int(outerCov*255.f+0.5f);
   if(dst)dst[px]=a>=254?col:blend565(dst[px],col,a);
   else if(a>=128)gfx->drawPixel(px,py,col);
  }
 }
}
static void countdown(int seconds,int phase,bool night,bool hasLimit=true){
 using namespace NavigationLayoutA;
 // Option A default: symmetrical right-primary slot (393, 218) opposite Speed (73, 218)!
 const int sx=393,sy=218;
 const SignalColors sc=(phase==1)?SignalColors{Classic::color(0xff6b63),Classic::color(0x581a24),Classic::color(0x210a0f),Classic::color(0xffffff)}:
  (phase==4)?SignalColors{Classic::color(0x52e69a),Classic::color(0x184d3a),Classic::color(0x0a241c),Classic::color(0xffffff)}:
  SignalColors{Classic::color(0xffc352),Classic::color(0x543712),Classic::color(0x211408),Classic::color(0xffffff)};
 signalDisc(sx,sy,30,sc);
 // Strictly preserve user's custom PanelR42Assets::Count0 / Count1 countdown font!
 char value[4];snprintf(value,sizeof(value),"%d",constrain(seconds,1,999));
 const unsigned digits=strlen(value);
 const PanelPaint::Mask *face=digits<3?PanelR42Assets::Count0:PanelR42Assets::Count1;
 const int gap=3;
 int w=int(digits-1)*gap,h=0;
 for(const char *c=value;*c;c++){
  w+=face[*c-'0'].width;
  h=max(h,int(face[*c-'0'].height));
 }
 int x=sx-w/2;
 for(const char *c=value;*c;c++){
  const auto &glyph=face[*c-'0'];
  PanelPaint::draw(glyph,x-glyph.x,sy-h/2-glyph.y,Classic::color(0xf7fafb));
  x+=glyph.width+gap;
 }
 (void)night;(void)hasLimit;
}
static void __attribute__((optimize("O3"))) smoothCapsule(float cx,float cy,float width,float height,uint16_t fill,uint16_t rim,int fillAlpha,int rimAlpha){
 uint16_t *fb=gfx->getFramebuffer();
 const float r=height*.5f,straight=fmaxf(0.f,width*.5f-r);
 const int x0=max(0,(int)floorf(cx-width*.5f-2.f)),x1=min(465,(int)ceilf(cx+width*.5f+2.f));
 const int y0=max(0,(int)floorf(cy-r-2.f)),y1=min(465,(int)ceilf(cy+r+2.f));
 for(int py=y0;py<=y1;py++){
  const float yy=(py+.5f)-cy;
  uint16_t *dst=fb?fb+py*466:nullptr;
  for(int px=x0;px<=x1;px++){
   const float xx=fmaxf(0.f,fabsf((px+.5f)-cx)-straight),d=sqrtf(xx*xx+yy*yy);
   const float cov=hudClamp01(r+0.6f-d);
   if(cov<=0.005f)continue;
   const float rimT=hudSmooth01(r-1.9f,r-0.7f,d);
   const uint16_t col=rimT<=0.01f?fill:(rimT>=0.99f?rim:blend565(fill,rim,int(rimT*255.f)));
   const int a=min(255,int((fillAlpha*(1.f-rimT)+rimAlpha*rimT)*cov+0.5f));
   if(dst){if(a>=254)dst[px]=col;else if(a>1)dst[px]=blend565(dst[px],col,a);}
   else if(a>=128)gfx->drawPixel(px,py,col);
  }
 }
}
static void __attribute__((optimize("O3"))) capsule(int center,int y,int width,int height,uint16_t fill,uint16_t edge){
 smoothCapsule(float(center),float(y),float(width),float(height),fill,edge,255,255);
}
static void largeSignalNumber(const char *value,int right,int y,int height,uint16_t color){
 static constexpr uint8_t digits[]={63,6,91,79,102,109,125,7,127,111};
 const int w=height/2,t=max(3,w/5),gap=max(3,w/6);
 const int count=strlen(value);
 // All segments have clipped corners and a one-pixel antialias transition.
 auto segment=[&](int x0,int y0,int sx,int sy){
  for(int dy=0;dy<sy;dy++)for(int dx=0;dx<sx;dx++){
   const int corner=min(dx,sx-1-dx)+min(dy,sy-1-dy);
   const int alpha=constrain((corner-t/2)*153+131,0,255);
   Classic::pixel(x0+dx,y0+dy,color,alpha);
  }
 };
 int width=gap*(count-1);
 for(const char *c=value;*c;c++)width+=*c=='1'?t:w;
 int x=right-width,top=y-height/2,half=height/2;
 for(const char *c=value;*c;c++){
  const auto bits=digits[*c-'0'];
  if(*c=='1'){
   segment(x,top+t/2,t,half-t);
   segment(x,y+t/2,t,half-t);
   x+=t+gap;
   continue;
  }
  if(bits&1)segment(x+t/2,top,w-t,t);
  if(bits&2)segment(x+w-t,top+t/2,t,half-t);
  if(bits&4)segment(x+w-t,y+t/2,t,half-t);
  if(bits&8)segment(x+t/2,top+height-t,w-t,t);
  if(bits&16)segment(x,y+t/2,t,half-t);
  if(bits&32)segment(x,top+t/2,t,half-t);
  if(bits&64)segment(x+t/2,y-t/2,w-t,t);
  x+=w+gap;
 }
}
static void junctionHud(const Hud &h,bool night){
 constexpr int cy=107,r=29;
 char value[4];snprintf(value,sizeof(value),"%d",constrain(h.phaseSeconds,1,999));
 const int count=strlen(value),width=count==1?138:count==2?164:186;
 const auto colors=signalColors(h.phaseStatus,night);
 capsule(233,cy,width,66,Classic::color(night?0x101e27:0xe1eaed),
  Classic::color(night?0x304451:0xb9ccd2));
 const int arrow=233+width/2-r-7;
 signalDisc(arrow,cy,r,colors);
 const int numberEnd=arrow-r-25;
 largeSignalNumber(value,numberEnd,cy,count<3?50:44,colors.text);
 Classic::text(Second16,"s",numberEnd+7,cy+18,colors.text,colors.text);
 const uint16_t ink=Classic::color(0xf7fffc);
 if(h.direction==1){
  Classic::stroke(arrow,cy+14,arrow,cy-14,5,ink);
  Classic::stroke(arrow-10,cy-4,arrow,cy-14,5,ink);
  Classic::stroke(arrow,cy-14,arrow+10,cy-4,5,ink);
 }else{
  const int s=h.direction==0?-1:1;
  Classic::stroke(arrow-13*s,cy+14,arrow-13*s,cy+1,5,ink);
  Classic::stroke(arrow-13*s,cy+1,arrow-9*s,cy-7,5,ink);
  Classic::stroke(arrow-9*s,cy-7,arrow+13*s,cy-8,5,ink);
  Classic::stroke(arrow+4*s,cy-17,arrow+13*s,cy-8,5,ink);
  Classic::stroke(arrow+13*s,cy-8,arrow+4*s,cy+1,5,ink);
 }
}
static SpeedInkBounds speedInkBounds(const Classic::Face &face,const char *text){
 SpeedInkBounds b;int pen=0;
 for(;*text;text++)if(const char *at=strchr(face.set,*text)){
  const auto &g=face.g[at-face.set];
  b.left=min(b.left,pen+g.x);b.right=max(b.right,pen+g.x+g.w);
  b.top=min<int>(b.top,g.y);b.bottom=max(b.bottom,g.y+g.h);
  pen+=g.advance;
 }
 return b;
}
// VTX6.4 Option 1 Frosted Coastal Glass Speed Gauge (true optical frosted blur + translucent deep-teal frost + silver rim + 3D float!)
static void __attribute__((optimize("O3"))) drawSpeedBadge(const char *text,uint16_t valueInk,uint16_t unitInk){
 constexpr int cx=73,cy=218,gap=4,box=72,half=36;
 constexpr float r=33.0f;
 uint16_t *fb=gfx->getFramebuffer();
 if(!fb){
  Classic::disc(cx,cy,34,Classic::color(0x769a91));
  Classic::disc(cx,cy,33,Classic::color(0x102326));
  const char *unit="km/h";
  const auto value=speedInkBounds(Speed32,text),units=speedInkBounds(SpeedUnit14,unit);
  const int valueHeight=value.bottom-value.top, unitHeight=units.bottom-units.top;
  const int top=cy-(valueHeight+gap+unitHeight)/2;
  Classic::text(Speed32,text,cx-(value.left+value.right)*.5f,top-value.top,valueInk,valueInk);
  Classic::text(SpeedUnit14,unit,cx-(units.left+units.right)*.5f,top+valueHeight+gap-units.top,unitInk,unitInk);
  return;
 }
 static uint16_t *glassCol=nullptr;
 static uint8_t *glassAlpha=nullptr;
 static uint16_t *blurSnap=nullptr;
 static int8_t spanL[box],spanR[box];
 static bool spansInit=false;
 if(!spansInit){
  spansInit=true;
  glassCol=(uint16_t*)ps_malloc(box*box*sizeof(uint16_t));
  glassAlpha=(uint8_t*)ps_malloc(box*box);
  blurSnap=(uint16_t*)ps_malloc(box*box*sizeof(uint16_t));
  const uint16_t rimTop=Classic::color(0xf0faf8),rimBot=Classic::color(0x6b959a);
  const uint16_t faceTop=Classic::color(0x1a3f46),faceBot=Classic::color(0x0b2025);
  const float fillA=166.f; // Slightly stronger frosted-glass density per user request (airy, never heavy black!)
  for(int j=0;j<box;j++){
   const float dy=(j-half)+.5f,dy2=dy*dy;
   const float gt=hudClamp01((dy+r)/(2.f*r));
   const uint16_t rimC=blend565(rimTop,rimBot,int(gt*255.f));
   const uint16_t faceC=blend565(faceTop,faceBot,int(gt*255.f));
   int l=box,rg=-1;
   for(int i=0;i<box;i++){
    const float dx=(i-half)+.5f,d=sqrtf(dx*dx+dy2);
    const float cov=hudClamp01((r+0.65f-d)/1.25f);
    if(cov>0.005f){
     if(i<l)l=i;rg=i;
     const float rimT=hudSmooth01(r-2.2f,r-1.0f,d);
     const float sheen=(1.f-rimT)*hudClamp01(1.f-gt*2.1f)*0.22f;
     const uint16_t frostC=sheen>0.01f?blend565(faceC,Classic::color(0xffffff),int(sheen*255.f)):faceC;
     const uint16_t col=rimT<=0.01f?frostC:(rimT>=0.99f?rimC:blend565(frostC,rimC,int(rimT*255.f)));
     const int effA=min(255,int((fillA*(1.f-rimT)+235.f*rimT)*cov+0.5f));
     if(glassCol)glassCol[j*box+i]=col;
     if(glassAlpha)glassAlpha[j*box+i]=(uint8_t)effA;
    }else if(glassAlpha){
     glassAlpha[j*box+i]=0;
    }
   }
   spanL[j]=(int8_t)l;spanR[j]=(int8_t)rg;
  }
 }
 drawSoftCircleShadow(float(cx),float(cy),r,5.0f,9.2f,0.46f);
 // Snapshot background inside disc box for fast true optical frosted-glass blur (r=2px 5-tap)!
 if(blurSnap){
  for(int j=0;j<box;j++){
   const int py=cy-half+j;
   if((unsigned)py<466u)memcpy(blurSnap+j*box,fb+py*466+(cx-half),box*sizeof(uint16_t));
  }
 }
 for(int j=0;j<box;j++){
  const int py=cy-half+j;if((unsigned)py>=466u||spanL[j]>spanR[j])continue;
  uint16_t *dst=fb+py*466+(cx-half);
  const uint16_t *gc=glassCol?glassCol+j*box:nullptr;
  const uint8_t *ga=glassAlpha?glassAlpha+j*box:nullptr;
  const int jm2=max(0,j-2),jp2=min(box-1,j+2);
  for(int i=spanL[j];i<=spanR[j];i++){
   const uint8_t a=ga?ga[i]:175;
   const uint16_t col=gc?gc[i]:Classic::color(0x143238);
   uint16_t bg=dst[i];
   if(blurSnap&&a<248){
    const int im2=max(0,i-2),ip2=min(box-1,i+2);
    const uint16_t c0=blurSnap[j*box+i],c1=blurSnap[jm2*box+i],c2=blurSnap[jp2*box+i],c3=blurSnap[j*box+im2],c4=blurSnap[j*box+ip2];
    const uint32_t rSum=((c0>>11)&31)+((c1>>11)&31)+((c2>>11)&31)+((c3>>11)&31)+((c4>>11)&31);
    const uint32_t gSum=((c0>>5)&63)+((c1>>5)&63)+((c2>>5)&63)+((c3>>5)&63)+((c4>>5)&63);
    const uint32_t bSum=(c0&31)+(c1&31)+(c2&31)+(c3&31)+(c4&31);
    bg=uint16_t(((rSum/5)<<11)|((gSum/5)<<5)|(bSum/5));
   }
   dst[i]=a>=254?col:blend565(bg,col,a);
  }
 }
 const char *unit="km/h";
 const auto value=speedInkBounds(Speed32,text),units=speedInkBounds(SpeedUnit14,unit);
 const int valueHeight=value.bottom-value.top, unitHeight=units.bottom-units.top;
 const int top=cy-(valueHeight+gap+unitHeight)/2;
 floatText(Speed32,text,cx-(value.left+value.right)*.5f,top-value.top,valueInk,valueInk,1,1,115);
 Classic::text(SpeedUnit14,unit,cx-(units.left+units.right)*.5f,top+valueHeight+gap-units.top,unitInk,unitInk);
}
static void upperAndSideHud(const Hud &h,const Palette &p,bool night,bool speedBadge,uint16_t rim,bool shiftCompassLeft=false){
 if(h.minuteOfDay>=0){
  char n[6];snprintf(n,sizeof(n),"%02d:%02d",h.minuteOfDay/60,h.minuteOfDay%60);
  const float cx=233-Classic::width(MetaStrong18,n)/2;
  if(speedBadge&&!rim)floatText(MetaStrong18,n,cx,43,Classic::color(0xffffff),Classic::color(0xe6f1ef),2,1);
  else guideText(MetaStrong18,n,cx,43,p.ink,rim);
 }
 if(h.speed>=0){
  char n[5];snprintf(n,sizeof(n),"%d",min(h.speed,999));
  const auto ink=h.speedLimit>0&&h.speed>h.speedLimit?Classic::color(0xff5a52):p.ink;
  if(speedBadge)drawSpeedBadge(n,ink,p.muted);
  else{
   Classic::centered(Speed46,n,73,217,ink);
   Classic::centered(SpeedUnit14,"km/h",73,239,p.muted);
  }
 }
 if(h.showNorth){
  if(speedBadge&&gfx->getFramebuffer()){
   // 3D Jeweled Motorcycle Compass at 4:15 (377, 286); shifts cleanly to left (89, 290) when traffic-light disc is active!
   drawJeweledCompass3D(shiftCompassLeft?89.f:377.f,shiftCompassLeft?290.f:286.f,h.northX,h.northY);
  }else{
   constexpr int x=391,y=296;
   Classic::disc(x,y,14.5f,p.muted);
   Classic::disc(x,y,13.4f,p.background);
   const float nx=h.northX,ny=h.northY,tx=x+nx*9,ty=y+ny*9;
   Classic::stroke(x-nx*5,y-ny*5,tx,ty,2.5f,p.accent);
   Classic::stroke(tx,ty,x+nx*1-ny*4,y+ny*1+nx*4,2.5f,p.accent);
   Classic::stroke(tx,ty,x+nx*1+ny*4,y+ny*1-nx*4,2.5f,p.accent);
   Classic::stroke(x-3.5f,y+30,x-3.5f,y+22,1.4f,p.muted);
   Classic::stroke(x-3.5f,y+22,x+3.5f,y+30,1.4f,p.muted);
   Classic::stroke(x+3.5f,y+30,x+3.5f,y+22,1.4f,p.muted);
  }
 }
 if(h.battery>=0){
  const bool low=h.battery<10;
  const uint16_t ink=Classic::color(low?(night?0xffa69b:0x762e22):(night?0xe9c074:0x624517));
  const uint16_t base=Classic::color(low?(night?0x331a1b:0xf5d7cd):(night?0x262013:0xf1e4c6));
  capsule(313,52,59,22,base,h.batteryPulse?ink:base);
  gfx->drawRoundRect(289,48,13,8,2,ink);
  Classic::stroke(304,50,304,54,1.4f,ink);
  Classic::stroke(291,52,294,52,1.4f,ink);
  char n[4];snprintf(n,sizeof(n),"%d",h.battery);
  const float x=320-Classic::width(MetaStrong14,n)/2;
  Classic::text(MetaStrong14,n,x,56,ink,ink);
  Classic::stroke(331,56,336,48,1.15f,ink);
  Classic::disc(331.5f,49,1,ink);Classic::disc(335.5f,55,1,ink);
 }
}
static void __attribute__((optimize("O3"))) laneHighlight(int x,int y,int width,bool night){
 uint16_t *fb=gfx->getFramebuffer();
 const int hw=width/2,hh=22,radius=10;
 const auto rim=Classic::color(night?0x478390:0x6b99a5);
 const auto fill=Classic::color(night?0x143641:0xd4edf1);
 for(int yy=-hh;yy<=hh;yy++){
  const int py=y+yy;if((unsigned)py>=466)continue;
  const float dy=fabsf(yy+.5f)-hh+radius;
  uint16_t *dst=fb?fb+py*466:nullptr;
  for(int xx=-hw;xx<=hw;xx++){
   const int px=x+xx;if((unsigned)px>=466)continue;
   const float dx=fabsf(xx+.5f)-hw+radius;
   const float r=dx>0&&dy>0?hypotf(dx,dy):max(dx,dy);
   if(r<radius+.5f){
    const int alpha=int(min(1.f,radius+.5f-r)*255);
    const int outline=int(max(0.f,min(1.f,r-radius+1.65f))*255);
    const uint16_t col=outline?blend565(fill,rim,outline):fill;
    if(dst)dst[px]=alpha>=255?col:blend565(dst[px],col,alpha);
    else if(alpha>=128)gfx->drawPixel(px,py,col);
   }
  }
 }
}
// Single-pass SDF lane arrow (silky smooth anti-aliased strokes, ZERO joint jaggies, NO outer black bar; preserves recommended lane highlight card!)
static void __attribute__((optimize("O3"))) drawSmoothLaneArrow(float cx,float yTop,uint8_t flags,uint16_t col,float halfStroke,bool recommended,bool night){
 uint16_t *fb=gfx->getFramebuffer();
 if(!fb||!flags)return;
 struct Seg{float ax,ay,bx,by;};
 Seg segs[16];int segN=0;
 float shiftX=0.f;
 if((flags&2)&&!(flags&4))shiftX=2.5f;
 else if((flags&4)&&!(flags&2))shiftX=-2.5f;
 cx+=shiftX;
 auto add=[&](float ax,float ay,float bx,float by){if(segN<16)segs[segN++]={cx+ax,yTop+ay,cx+bx,yTop+by};};
 constexpr float stemBot=24.5f;
 if(flags&1){add(0.f,stemBot,0.f,3.5f);add(-5.2f,8.8f,0.f,3.2f);add(0.f,3.2f,5.2f,8.8f);}
 for(int side:{-1,1})if(flags&(side<0?2:4)){
  const float bendY=(flags&1)?14.5f:11.5f;
  add(0.f,stemBot,0.f,bendY+3.0f);
  add(0.f,bendY+3.0f,side*2.2f,bendY+0.6f);
  add(side*2.2f,bendY+0.6f,side*9.8f,bendY+0.6f);
  add(side*5.2f,bendY-4.0f,side*10.2f,bendY+0.6f);
  add(side*10.2f,bendY+0.6f,side*5.2f,bendY+5.2f);
 }
 for(int side:{-1,1})if(flags&(side<0?8:16)){
  add(0.f,stemBot,0.f,7.5f);add(0.f,7.5f,side*3.0f,4.2f);add(side*3.0f,4.2f,side*7.5f,4.2f);
  add(side*7.5f,4.2f,side*10.2f,7.5f);add(side*10.2f,7.5f,side*10.2f,17.5f);
  add(side*14.2f,13.5f,side*10.2f,17.8f);add(side*10.2f,17.8f,side*6.2f,13.5f);
 }
 const int x0=max(0,(int)floorf(cx-19.f)),x1=min(465,(int)ceilf(cx+19.f));
 const int y0=max(0,(int)floorf(yTop-3.f)),y1=min(465,(int)ceilf(yTop+30.f));
 const uint16_t shCol=Classic::color(0x03090c);
 const float shMax=recommended?0.f:(night?125.f:170.f);
 for(int py=y0;py<=y1;py++){
  uint16_t *row=fb+py*466;const float fy=py+0.5f;
  for(int px=x0;px<=x1;px++){
   const float fx=px+0.5f;float dInk=1e9f,dSh=1e9f;
   for(int i=0;i<segN;i++){
    const auto &s=segs[i];
    float d1=hudSdSeg(fx,fy,s.ax,s.ay,s.bx,s.by);if(d1<dInk)dInk=d1;
    if(!recommended){float d2=hudSdSeg(fx,fy-1.6f,s.ax,s.ay,s.bx,s.by);if(d2<dSh)dSh=d2;}
   }
   if(!recommended){
    const float haloCov=hudClamp01((halfStroke+2.0f-fminf(dInk,dSh))/2.2f);
    if(haloCov>0.01f)row[px]=blend565(row[px],shCol,int(haloCov*shMax));
   }
   const float inkCov=hudClamp01((halfStroke+0.65f-dInk)/1.25f);
   if(inkCov>0.01f){const int a=int(inkCov*255.f+0.5f);row[px]=a>=254?col:blend565(row[px],col,a);}
  }
 }
}
static float laneInkCenter(uint8_t flags){
 float left=-2,right=2;
 if(flags&1){left=-6;right=6;}
 if(flags&2)left=-12;
 if(flags&4)right=12;
 if(flags&8)left=-16;
 if(flags&16)right=16;
 return (left+right)*.5f;
}
static void drawHud(const Hud &h,bool night,bool layoutA=false,const Palette *custom=nullptr,bool speedBadge=false,uint16_t rim=0){
 const Palette p=custom?*custom:palette(night);
 // User-confirmed meaning: red marker follows actual completed trip fraction.
 // Unknown progress hides the marker; no fixed example or speed-limit meaning.
 drawProgressArc(h,p,layoutA);

 // Dedicated guidance band: forward map geometry extends behind the lane row, no card/scrim.
 const bool phase=h.phaseSeconds>0&&(h.phaseStatus==1||h.phaseStatus==4||h.phaseStatus==-1);
 const bool wait=layoutA&&phase&&h.waitAtSignal&&h.direction>=0&&h.direction<=2;
 const bool floatStyle=layoutA&&speedBadge&&!rim;
 if(layoutA)upperAndSideHud(h,p,night,speedBadge,rim,phase&&!wait);
 if(wait)junctionHud(h,night);
 else if(h.guidance&&h.distance>=0){
  char n[12];const char *u;unitDistance(h.distance,n,sizeof(n),u);
  bool arrow=h.direction>=0&&h.direction<6;
  float aw=arrow?TurnBounds[h.direction][2]-TurnBounds[h.direction][0]:0;
  float uw=Classic::width(Unit28,u),fixed=uw+8+(arrow?aw+14:0);
  const Classic::Face &face=Classic::width(Distance132,n)+fixed<=340?Distance132:
    Classic::width(Distance116,n)+fixed<=340?Distance116:
    Classic::width(Distance96,n)+fixed<=340?Distance96:Speed54;
  float w=Classic::width(face,n),x=233-(w+fixed)/2;
  const uint16_t hiInk=floatStyle?Classic::color(0xffffff):p.ink;
  const uint16_t loInk=floatStyle?Classic::color(0xe6f1ef):p.ink;
  const uint16_t hiMut=floatStyle?Classic::color(0xd4e6e6):p.muted;
  const uint16_t loMut=floatStyle?Classic::color(0xb2cbcc):p.muted;
  if(arrow){
   const int left=lroundf(x)-TurnBounds[h.direction][0];
   if(floatStyle)floatMask(*Turns[h.direction],left,61,hiInk,loInk,3,1);
   else{
    glyphRim(*Turns[h.direction],left,61,rim);
    Classic::mask(*Turns[h.direction],left,61,p.ink,p.ink);
   }
   x+=aw+14;
  }
  if(floatStyle){
   floatText(face,n,x,154,hiInk,loInk,3,1);
   floatText(Unit28,u,x+w+8,154,hiMut,loMut,2,1);
  }else{
   guideText(face,n,x,154,p.ink,rim);
   guideText(Unit28,u,x+w+8,154,p.muted,rim);
  }
 }else guideText(Distance132,"--",233-Classic::width(Distance132,"--")/2,154,p.muted,rim);
 const int count=max(0,min(8,h.laneCount));
 const float step=layoutA?(count>4?34.f:(floatStyle?44.f:57.f)):(count>4?23.f:41.f),laneCenter=layoutA?233.f:203.f;
 for(int i=0;i<count;i++){
  const float x=laneCenter+(i-(count-1)*.5f)*step;
  const auto outline=Classic::color(night?0x071016:0xEAE6DB);
  const bool dense=count>4;
  if(layoutA){
   const bool rec=h.laneRecommended[i]!=0;
   const uint8_t flags=rec?h.laneRecommended[i]:h.laneAllowed[i];
   if(!flags)continue;
   if(floatStyle){
    if(rec)laneHighlight(lroundf(x),182,dense?30:38,true);
    drawSmoothLaneArrow(x,169.f,flags,rec?Classic::color(0xffffff):Classic::color(0xb0c4c8),rec?1.9f:1.45f,rec,night);
    continue;
   }
   const float sx=dense?.89f:1.15f;
   const float inkX=x-laneInkCenter(flags)*sx;
   if(rec)laneHighlight(lroundf(x),183,dense?32:40,night);
   laneArrow(inkX,169,flags,rec?Classic::color(night?0xbbf2fb:0x004d64):
             Classic::color(night?0xb2bec7:0x4b5b62),rec?4.7f:3.7f,sx);
   continue;
  }
  laneArrow(x,164,h.laneAllowed[i],outline,dense?5.3f:5.7f,dense?.85f:1.14f);
  laneArrow(x,164,h.laneAllowed[i],Classic::color(night?0xA3B4BF:0x52636B),dense?2.7f:3.1f,dense?.85f:1.14f);
  if(h.laneRecommended[i])laneArrow(x,164,h.laneRecommended[i],p.accent,dense?3.4f:4.2f,dense?.85f:1.14f);
 }
 if(phase&&layoutA){if(!wait)countdown(h.phaseSeconds,h.phaseStatus,night,h.speedLimit>0);}
 else if(phase){
  char n[12];snprintf(n,sizeof(n),"%d",h.phaseSeconds);
  float w=Classic::width(Seconds28,n),x=count?319:233-(w+26)/2+17;
  uint16_t c=Classic::color(h.phaseStatus==4?0x4CBC7B:h.phaseStatus==-1?0xF0B33D:0xE5534B);
  Classic::disc(x-12,175,6,c);
  Classic::text(Seconds28,n,x,185,p.ink,p.ink);
  Classic::text(Second16,"s",x+w+3,185,p.muted,p.muted);
 }
 // Live position remains at the projection's ground origin.
 if(layoutA){
  using namespace RideLayoutAssets;
  constexpr int top=NavigationLayoutA::PlayerY+ArrowTopOffset;
  const auto shadow=Classic::color(0x0e2530),body=Classic::color(night?0xd8f7ff:0x114b63);
  const auto inset=Classic::color(night?0x126187:0x9de9f9);
  Classic::mask(ArrowShadow,ArrowX,top,shadow,shadow);
  Classic::mask(ArrowBody,ArrowX,top,body,body);
  Classic::mask(ArrowInset,ArrowX,top,inset,inset);
 }else Classic::mask(Player,217,324,p.ink,p.ink);
 if(layoutA)fadeFooter(h,p,rim,floatStyle);
 else if(h.speed>=0){
  char n[12];snprintf(n,sizeof(n),"%d",h.speed);
  const auto &speedFace=Speed32;
  const int baseline=392;
  float w=Classic::width(speedFace,n),uw=Classic::width(SpeedUnit14,"km/h");
  float x=(!layoutA&&h.speedLimit>0?200:233)-(w+uw+7)/2;
  uint16_t c=h.speedLimit>0&&h.speed>h.speedLimit?Classic::color(0xE5534B):p.ink;
  Classic::text(speedFace,n,x,baseline,c,c);Classic::text(SpeedUnit14,"km/h",x+w+7,baseline,p.muted,p.muted);
 }
 if(h.speedLimit>0){
  const bool compactLim=layoutA&&phase&&!wait&&floatStyle;
  drawLimit(h.speedLimit,layoutA,
            layoutA?(compactLim?377:NavigationLayoutA::LimitX):303,
            layoutA?(compactLim?288:NavigationLayoutA::LimitY):378,
            compactLim);
 }
 if(h.trip&&!layoutA){
  char parts[2][32]={},n[16];const char *u;int count=0;
  bool eta=h.eta>=0&&h.eta/100<24&&h.eta%100<60;
  if(eta)snprintf(parts[count++],32,"%02d:%02d",h.eta/100,h.eta%100);
  if(h.remaining>=0){unitDistance(h.remaining,n,sizeof(n),u);snprintf(parts[count++],32,"%s %s",n,u);}
  float total=max(0,count-1)*16.f;
  for(int i=0;i<count;i++)total+=Classic::width(eta&&i==0?MetaStrong18:Meta18,parts[i]);
  float x=233-total/2;
  for(int i=0;i<count;i++){
   const auto &f=eta&&i==0?MetaStrong18:Meta18;uint16_t c=eta&&i==0?p.ink:p.muted;
   const int baseline=419;
   Classic::text(f,parts[i],x,baseline,c,c);x+=Classic::width(f,parts[i]);
   if(i+1<count){Classic::disc(x+8,baseline-7,1.3f,p.muted);x+=16;}
  }
 }

}
}
