#pragma once
#include "../resources/ClassicAssets.h"
namespace Classic {
static uint16_t rgb(int r,int g,int b){return ((r>>3)<<11)|((g>>2)<<5)|(b>>3);}
static uint16_t color(uint32_t c){return rgb(c>>16,(c>>8)&255,c&255);}
static uint16_t gradient(uint16_t a,uint16_t b,int row,int height,int x,int y){
 if(a==b)return a;
 static const int matrix[16]={0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
 int n=max(1,height-1),v=max(0,min(n,row)),d=matrix[(y&3)*4+(x&3)];
 auto channel=[&](int first,int last){return ((first*16*(n-v)+last*16*v)/n+d)>>4;};
 int r=channel(a>>11,b>>11),g=channel((a>>5)&63,(b>>5)&63),bl=channel(a&31,b&31);
 return (min(31,r)<<11)|(min(63,g)<<5)|min(31,bl);
}
static void pixel(int x,int y,uint16_t c,int alpha=255){
 if((unsigned)x>=466||(unsigned)y>=466||alpha<=0)return;
 uint16_t *fb=gfx->getFramebuffer();if(fb)fb[y*466+x]=alpha>=255?c:blend565(fb[y*466+x],c,alpha);
 else if(alpha>=128)gfx->drawPixel(x,y,c);
}
static int nibble(const uint8_t *p,int w,int x,int y){int v=pgm_read_byte(p+y*((w+1)/2)+x/2);return ((x&1)?v&15:v>>4)*17;}
static float width(const Face &face,const char *s,float spacing=0){float w=0;int n=0;for(;*s;s++){const char *c=strchr(face.set,*s);if(c){w+=face.g[c-face.set].advance;n++;}}return w+max(0,n-1)*spacing;}
static void __attribute__((optimize("O3"))) text(const Face &f,const char *s,float x,int baseline,uint16_t top,uint16_t bottom,float spacing=0){
 uint16_t *fb=gfx->getFramebuffer();
 const bool solid=top==bottom;
 for(;*s;s++){
  const char *c=strchr(f.set,*s);if(!c)continue;const Glyph &g=f.g[c-f.set];
  const int gx0=lroundf(x)+g.x, gy0=baseline+g.y, bpr=(g.w+1)>>1;
  if(fb&&solid){
   for(int y=0;y<g.h;y++){
    const int py=gy0+y;if((unsigned)py>=466)continue;
    uint16_t *dst=fb+py*466;
    const uint8_t *src=g.bits+y*bpr;
    for(int bx=0;bx<bpr;bx++){
     const uint8_t b=pgm_read_byte(src+bx);if(!b)continue;
     const int px=gx0+(bx<<1);
     const uint8_t hi=b>>4;
     if(hi&&(unsigned)px<466)dst[px]=hi==15?top:blend565(dst[px],top,hi*17);
     const uint8_t lo=b&15;
     if(lo&&((bx<<1)+1)<g.w&&(unsigned)(px+1)<466)dst[px+1]=lo==15?top:blend565(dst[px+1],top,lo*17);
    }
   }
  }else{
   for(int y=0;y<g.h;y++)for(int xx=0;xx<g.w;xx++){
    int px=gx0+xx,py=gy0+y;
    int a=nibble(g.bits,g.w,xx,y);if(a)pixel(px,py,gradient(top,bottom,y,g.h,px,py),a);
   }
  }
  x+=g.advance+spacing;
 }
}
static void centered(const Face &f,const char *s,int cx,int baseline,uint16_t col,float spacing=0){text(f,s,cx-width(f,s,spacing)/2,baseline,col,col,spacing);}
static void __attribute__((optimize("O3"))) disc(float cx,float cy,float radius,uint16_t col){
 uint16_t *fb=gfx->getFramebuffer();
 const float rOut=radius+.5f, rOut2=rOut*rOut;
 const float rIn=radius>.5f?radius-.5f:0.f, rIn2=rIn*rIn;
 const int y0=max(0,(int)floorf(cy-rOut)), y1=min(465,(int)ceilf(cy+rOut));
 const int x0=max(0,(int)floorf(cx-rOut)), x1=min(465,(int)ceilf(cx+rOut));
 for(int y=y0;y<=y1;y++){
  const float dy=y+.5f-cy, dy2=dy*dy;
  uint16_t *dst=fb?fb+y*466:nullptr;
  for(int x=x0;x<=x1;x++){
   const float dx=x+.5f-cx, d2=dx*dx+dy2;
   if(d2>=rOut2)continue;
   if(d2<=rIn2){if(dst)dst[x]=col;else gfx->drawPixel(x,y,col);continue;}
   const float a=rOut-sqrtf(d2);
   if(a>0){
    const int al=a>=1?255:int(a*255);
    if(dst)dst[x]=al>=255?col:blend565(dst[x],col,al);
    else if(al>=128)gfx->drawPixel(x,y,col);
   }
  }
 }
}
static void __attribute__((optimize("O3"))) stroke(float ax,float ay,float bx,float by,float size,uint16_t col){
 uint16_t *fb=gfx->getFramebuffer();
 const float dx=bx-ax,dy=by-ay,len=dx*dx+dy*dy,invLen=len>0?1.f/len:0.f,r=size*.5f;
 const float rOut=r+.5f, rOut2=rOut*rOut;
 const float rIn=r>.5f?r-.5f:0.f, rIn2=rIn*rIn;
 const int y0=max(0,(int)floorf(fminf(ay,by)-rOut)), y1=min(465,(int)ceilf(fmaxf(ay,by)+rOut));
 const int x0=max(0,(int)floorf(fminf(ax,bx)-rOut)), x1=min(465,(int)ceilf(fmaxf(ax,bx)+rOut));
 for(int y=y0;y<=y1;y++){
  const float py=y+.5f-ay;
  uint16_t *dst=fb?fb+y*466:nullptr;
  for(int x=x0;x<=x1;x++){
   const float px=x+.5f-ax;
   float t=(px*dx+py*dy)*invLen;t=t<0?0:(t>1?1:t);
   const float ex=px-t*dx, ey=py-t*dy, d2=ex*ex+ey*ey;
   if(d2>=rOut2)continue;
   if(d2<=rIn2){if(dst)dst[x]=col;else gfx->drawPixel(x,y,col);continue;}
   const float a=rOut-sqrtf(d2);
   if(a>0){
    const int al=a>=1?255:int(a*255);
    if(dst)dst[x]=al>=255?col:blend565(dst[x],col,al);
    else if(al>=128)gfx->drawPixel(x,y,col);
   }
  }
 }
}
static void __attribute__((optimize("O3"))) mask(const Mask &m,int x0,int y0,uint16_t top,uint16_t bottom){
 uint16_t *fb=gfx->getFramebuffer();
 if(fb&&top==bottom){
  const int bpr=(m.w+1)>>1;
  for(int y=0;y<m.h;y++){
   const int py=y0+y;if((unsigned)py>=466)continue;
   uint16_t *dst=fb+py*466;
   const uint8_t *src=m.bits+y*bpr;
   for(int bx=0;bx<bpr;bx++){
    const uint8_t b=pgm_read_byte(src+bx);if(!b)continue;
    const int px=x0+(bx<<1);
    const uint8_t hi=b>>4;
    if(hi&&(unsigned)px<466)dst[px]=hi==15?top:blend565(dst[px],top,hi*17);
    const uint8_t lo=b&15;
    if(lo&&((bx<<1)+1)<m.w&&(unsigned)(px+1)<466)dst[px+1]=lo==15?top:blend565(dst[px+1],top,lo*17);
   }
  }
  return;
 }
 for(int y=0;y<m.h;y++)for(int x=0;x<m.w;x++){int a=nibble(m.bits,m.w,x,y);if(a)pixel(x+x0,y+y0,gradient(top,bottom,y,m.h,x+x0,y+y0),a);}
}
static void picture(const Picture &p,int x0,int y0){for(int y=0;y<p.h;y++)for(int x=0;x<p.w;x++){int a=nibble(p.alpha,p.w,x,y);if(a)pixel(x+x0,y+y0,pgm_read_word(p.rgb+y*p.w+x),a);}}
// P1-01: one fixed RGB565 value across every unpainted background pixel.
// Night uses true black; day retains the approved light palette.
static void background(bool day=false){
 const uint16_t bg=day?0xEF3B:0x0000;
 uint16_t *fb=gfx->getFramebuffer();
 if(!fb){gfx->fillScreen(bg);return;}
 for(unsigned i=0;i<466u*466u;i++)fb[i]=bg;
}
struct ArcPixel{uint16_t x,y,phase;uint8_t a;};
static ArcPixel *outerArc=nullptr;static unsigned outerArcCount=0;
static void prepareArc(){
 if(outerArc)return;
 outerArc=(ArcPixel*)ps_malloc(9000*sizeof(ArcPixel));if(!outerArc)return;
 for(int y=12;y<=454;y++)for(int x=12;x<=454;x++){
  float dx=x+.5f-233,dy=y+.5f-233,r=hypotf(dx,dy),a=2.5f-fabsf(r-218);
  if(a<=0)continue;float angle=atan2f(dy,dx)*180/PI-135;if(angle<0)angle+=360;
  if(angle>270||outerArcCount>=9000)continue;
  outerArc[outerArcCount++]={(uint16_t)x,(uint16_t)y,(uint16_t)lroundf(angle*1023/270),(uint8_t)(a>=1?255:a*255)};
 }
}
static void progress(float value,bool day=false){
 prepareArc();int cutoff=value<0?-1:int(fminf(1,value)*1023);
 uint16_t track=color(day?0xC3C9C8:0x1C232A),accent=color(day?0x0B7FA8:0x7FD3EA);
 for(unsigned i=0;i<outerArcCount;i++){const ArcPixel &p=outerArc[i];pixel(p.x,p.y,p.phase<=cutoff?accent:track,p.a);}
 // No red marker here: a red tick without a real warning has no data meaning.
}
}
