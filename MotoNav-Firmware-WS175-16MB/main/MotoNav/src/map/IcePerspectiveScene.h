#pragma once
#include "IcePerspective.h"
#include "../graphics/ClassicDrawing.h"
#include "FadeRowBlend.h"
namespace IcePerspective {
static unsigned forwardFade(int y){return y<263?unsigned((263-max(MapTop,y))*200/108):0;}
// Serial host-test instrumentation only; no counters or shared state in firmware.
#ifdef ICE_PERSPECTIVE_TEST_COUNTS
struct SamplingCounts {uint64_t sourceBytes=0,samples=0,cellHits=0,cellMisses=0,emptyTiles=0;};
static SamplingCounts samplingCounts;
#define ICE_PERSPECTIVE_COUNT(field,n) (samplingCounts.field+=(n))
#else
#define ICE_PERSPECTIVE_COUNT(field,n) ((void)0)
#endif
struct Raster {
 // With soft=true, roadTiles contains uniform alpha (0..15), 16 for mixed.
 // With soft=false, it retains the legacy binary occupied-tile flags.
 const uint8_t *bytes=nullptr,*roadTiles=nullptr;
 int width=0,height=0,blocksWide=0;unsigned tileCount=0;
 float x0=0,y0=0,mpp=2;bool soft=false;bool refine=false;
};
static inline unsigned roadAt(const Raster &r,int x,int y){
 if((unsigned)x>=(unsigned)r.width||(unsigned)y>=(unsigned)r.height)return 0;
 unsigned k=(((y>>4)*r.blocksWide+(x>>4))<<8)|((y&15)<<4)|(x&15);
 ICE_PERSPECTIVE_COUNT(sourceBytes,1);
 unsigned v=r.bytes[k>>1];return ((k&1)?v>>4:v&15)==1;
}
static inline unsigned alphaAt(const Raster&r,int x,int y){
 if((unsigned)x>=(unsigned)r.width||(unsigned)y>=(unsigned)r.height)return 0;
 unsigned k=(((y>>4)*r.blocksWide+(x>>4))<<8)|((y&15)<<4)|(x&15);unsigned v=r.bytes[k>>1];return (k&1)?v>>4:v&15;
}
static inline unsigned alphaCoverage(const Raster&r,int32_t U,int32_t V){
 U-=32768;V-=32768;int x=U>>16,y=V>>16;unsigned fx=(U>>8)&255,fy=(V>>8)&255;
 unsigned a=alphaAt(r,x,y),b=alphaAt(r,x+1,y),c=alphaAt(r,x,y+1),d=alphaAt(r,x+1,y+1);
 return (a*(256-fx)*(256-fy)+b*fx*(256-fy)+c*(256-fx)*fy+d*fx*fy+1920)/3840;
}
// Worker-local cached bounded Catmull-Rom. Coordinates and output stay Q8.
// Interpolate coverage, never material/class identifiers. Flat central cells
// return exactly the previous result; borders retain the bilinear path.
class AlphaCellCache {
 int lastX=0,lastY=0; bool valid=false,cubic=false;
 unsigned a=0,b=0,c=0,d=0,lo=0,hi=0;int coeff[4][4]={};
 static int horner(const int *p,int t){return ((((p[0]*t)/256+p[1])*t/256+p[2])*t/256+p[3])/2;}
public:
 unsigned sample(const Raster&r,int32_t U,int32_t V){
  U-=32768;V-=32768;int x=U>>16,y=V>>16;
  if(!valid||x!=lastX||y!=lastY){
   lastX=x;lastY=y;valid=true;cubic=false;
   if((unsigned)x<(unsigned)(r.width-1)&&(unsigned)y<(unsigned)(r.height-1)&&(x&15)!=15&&(y&15)!=15){
    unsigned block=(y>>4)*r.blocksWide+(x>>4);
    if(r.roadTiles&&block<r.tileCount&&r.roadTiles[block]<16)a=b=c=d=r.roadTiles[block];
    else{unsigned k=(block<<8)|((y&15)<<4)|(x&15);const uint8_t*p=r.bytes+(k>>1);unsigned t=p[0],v=p[8];
     if(x&1){a=t>>4;b=p[1]&15;c=v>>4;d=p[9]&15;}else{a=t&15;b=t>>4;c=v&15;d=v>>4;}}
   }else{a=alphaAt(r,x,y);b=alphaAt(r,x+1,y);c=alphaAt(r,x,y+1);d=alphaAt(r,x+1,y+1);}
   lo=min(min(a,b),min(c,d));hi=max(max(a,b),max(c,d));
   if(r.refine&&lo!=hi&&x>=1&&y>=1&&x<r.width-2&&y<r.height-2){
    cubic=true;
    const bool local=(x&15)>=1&&(x&15)<=13&&(y&15)>=1&&(y&15)<=13;
    unsigned k=local?((((y-1)>>4)*r.blocksWide+((x-1)>>4))<<8)|(((y-1)&15)<<4)|((x-1)&15):0;
    const uint8_t *source=local?r.bytes+(k>>1):nullptr;
    for(int j=0;j<4;j++){
     int v[4];
     if(local){unsigned a=source[0],b=source[1],c=(k&1)?source[2]:0;
      v[0]=(k&1)?a>>4:a&15;v[1]=(k&1)?b&15:a>>4;v[2]=(k&1)?b>>4:b&15;v[3]=(k&1)?c&15:b>>4;source+=8;
     }else for(int i=0;i<4;i++)v[i]=alphaAt(r,x+i-1,y+j-1);
     coeff[j][0]=(-v[0]+3*v[1]-3*v[2]+v[3])*256;
     coeff[j][1]=(2*v[0]-5*v[1]+4*v[2]-v[3])*256;
     coeff[j][2]=(-v[0]+v[2])*256;coeff[j][3]=2*v[1]*256;
    }
   }
  }
  if(lo==hi)return ((a*256+7)*4370)>>16;
  int fx=(U>>8)&255,fy=(V>>8)&255;
  if(cubic){int v[4];for(int i=0;i<4;i++)v[i]=horner(coeff[i],fx);
   int p[4]={-v[0]+3*v[1]-3*v[2]+v[3],2*v[0]-5*v[1]+4*v[2]-v[3],-v[0]+v[2],2*v[1]};
   int value=max(int(lo)*256,min(int(hi)*256,horner(p,fy)));return ((value+7)*4370)>>16;
  }
  int top=int(a)*256+(int(b)-int(a))*fx,bottom=int(c)*256+(int(d)-int(c))*fx;
  return (top*256+(bottom-top)*fy+1920)/3840;
 }
};
static inline unsigned coverage(const Raster &r,int32_t U,int32_t V){
 U-=32768;V-=32768;int x=U>>16,y=V>>16;unsigned a,b,c,d;
 if((unsigned)x<(unsigned)(r.width-1)&&(unsigned)y<(unsigned)(r.height-1)&&(x&15)!=15&&(y&15)!=15){
  unsigned block=(y>>4)*r.blocksWide+(x>>4);
  if(r.roadTiles&&block<r.tileCount&&!r.roadTiles[block])return 0;
  unsigned k=(block<<8)|((y&15)<<4)|(x&15);const uint8_t *p=r.bytes+(k>>1);unsigned t=p[0],v=p[8];
  if(x&1){a=(t>>4)==1;b=(p[1]&15)==1;c=(v>>4)==1;d=(p[9]&15)==1;}
  else{a=(t&15)==1;b=(t>>4)==1;c=(v&15)==1;d=(v>>4)==1;}
 }else{a=roadAt(r,x,y);b=roadAt(r,x+1,y);c=roadAt(r,x,y+1);d=roadAt(r,x+1,y+1);}
 if(a==b&&a==c&&a==d)return a?256:0;
 unsigned fx=(U>>8)&255,fy=(V>>8)&255;
 return (a*(256-fx)*(256-fy)+b*fx*(256-fy)+c*(256-fx)*fy+d*fx*fy+128)>>8;
}
// A small separable [1,2,1]/4 reconstruction filter softens the stair steps
// already present in a classified 2m raster when enlarged. It cannot restore
// missing source detail. Numeric class IDs themselves are never interpolated.
static inline unsigned featherCoverage(const Raster &r,int32_t U,int32_t V){
 U-=32768;V-=32768;int x=U>>16,y=V>>16;
 if(r.roadTiles&&(x&15)>=1&&(x&15)<=13&&(y&15)>=1&&(y&15)<=13&&
    x>=1&&y>=1&&x<r.width-2&&y<r.height-2){
  unsigned block=(y>>4)*r.blocksWide+(x>>4);
  if(block<r.tileCount&&!r.roadTiles[block])return 0;
 }
 unsigned fx=(U>>8)&255,fy=(V>>8)&255;
 unsigned wx[4]={256-fx,512-fx,256+fx,fx},wy[4]={256-fy,512-fy,256+fy,fy};
 unsigned mass=0;
 if(x>=1&&y>=1&&x<r.width-2&&y<r.height-2&&(x&15)>=1&&(x&15)<=13&&(y&15)>=1&&(y&15)<=13){
  // Same 4x4 binary filter, one tiled address and 8/12 sequential byte reads.
  // Avoid sixteen repeated address/bounds calculations on the common path.
  unsigned k=((((y-1)>>4)*r.blocksWide+((x-1)>>4))<<8)|(((y-1)&15)<<4)|((x-1)&15);
  const uint8_t *p=r.bytes+(k>>1);
  for(int j=0;j<4;j++,p+=8){
   ICE_PERSPECTIVE_COUNT(sourceBytes,(k&1)?3:2);
   unsigned a=p[0],b=p[1],c=(k&1)?p[2]:0;
   unsigned v[4]={(k&1)?a>>4:a&15,(k&1)?b&15:a>>4,(k&1)?b>>4:b&15,(k&1)?c&15:b>>4};
   unsigned row=0;for(int i=0;i<4;i++)if(v[i]==1)row+=wx[i];
   mass+=row*wy[j];
  }
  return (mass+2048)>>12;
 }
 for(int j=0;j<4;j++){
  unsigned row=0;for(int i=0;i<4;i++)row+=roadAt(r,x+i-1,y+j-1)*wx[i];
  mass+=row*wy[j];
 }
 return (mass+2048)>>12;
}
// Four exact [1,2,1]x[1,2,1] nodes for the most recently sampled source cell.
// This call-local object lives on each worker's stack, never in PSRAM. Adjacent
// enlarged output pixels often share a cell; only their Q8 fractions differ.
class CellCoverage {
 int lastX=0,lastY=0;bool valid=false;uint8_t nodes[4]={};
 void load(const Raster&r,int x,int y){
  lastX=x;lastY=y;valid=true;ICE_PERSPECTIVE_COUNT(cellMisses,1);
  bool interior=x>=1&&y>=1&&x<r.width-2&&y<r.height-2&&
   (x&15)>=1&&(x&15)<=13&&(y&15)>=1&&(y&15)<=13;
  if(interior&&r.roadTiles){
   unsigned block=(y>>4)*r.blocksWide+(x>>4);
   if(block<r.tileCount&&!r.roadTiles[block]){
    nodes[0]=nodes[1]=nodes[2]=nodes[3]=0;ICE_PERSPECTIVE_COUNT(emptyTiles,1);return;
   }
  }
  unsigned left[4],right[4];
  if(interior){
   unsigned k=((((y-1)>>4)*r.blocksWide+((x-1)>>4))<<8)|(((y-1)&15)<<4)|((x-1)&15);
   const uint8_t*p=r.bytes+(k>>1);
   for(int j=0;j<4;j++,p+=8){
    ICE_PERSPECTIVE_COUNT(sourceBytes,(k&1)?3:2);
    unsigned a=p[0],b=p[1],c=(k&1)?p[2]:0;
    unsigned p0=((k&1)?a>>4:a&15)==1,p1=((k&1)?b&15:a>>4)==1;
    unsigned p2=((k&1)?b>>4:b&15)==1,p3=((k&1)?c&15:b>>4)==1;
    left[j]=p0+2*p1+p2;right[j]=p1+2*p2+p3;
   }
  }else for(int j=0;j<4;j++){
   unsigned a=roadAt(r,x-1,y+j-1),b=roadAt(r,x,y+j-1),c=roadAt(r,x+1,y+j-1),d=roadAt(r,x+2,y+j-1);
   left[j]=a+2*b+c;right[j]=b+2*c+d;
  }
  nodes[0]=left[0]+2*left[1]+left[2];nodes[1]=right[0]+2*right[1]+right[2];
  nodes[2]=left[1]+2*left[2]+left[3];nodes[3]=right[1]+2*right[2]+right[3];
 }
public:
 unsigned sample(const Raster&r,int32_t U,int32_t V){
  ICE_PERSPECTIVE_COUNT(samples,1);
  U-=32768;V-=32768;int x=U>>16,y=V>>16;
  if(!valid||x!=lastX||y!=lastY)load(r,x,y);else ICE_PERSPECTIVE_COUNT(cellHits,1);
  if(!(nodes[0]|nodes[1]|nodes[2]|nodes[3]))return 0;
  unsigned fx=(U>>8)&255,fy=(V>>8)&255;
  return (nodes[0]*(256-fx)*(256-fy)+nodes[1]*fx*(256-fy)+nodes[2]*(256-fx)*fy+nodes[3]*fx*fy+2048)>>12;
 }
};
static inline void backgroundSpan(uint16_t *row,int first,int end,uint16_t bg){
 int n=end-first;if(n<=0)return;
 if(!bg){memset(row+first,0,size_t(n)*2);return;}
 if(n>=32){uint16_t block[32];for(int i=0;i<32;i++)block[i]=bg;while(n>=32){memcpy(row+first,block,sizeof(block));first+=32;n-=32;}}
 for(int x=first;x<end;x++)row[x]=bg;
}
static int roadOpacity(int y,bool dimLower){
 int alpha=fade(y);
 if(dimLower&&y>245)alpha=(alpha*(255-min(82,y-245))+127)/255;
 return alpha;
}
static const uint16_t *prepareRoadColors(uint16_t bg,uint16_t road,bool faded,bool dimLower){
 static uint16_t *table=nullptr;
 static uint16_t lastBg=0,lastRoad=0;
 static bool lastFade=false,lastDim=false,valid=false,attempted=false;
 if(!attempted){
  attempted=true;
  table=(uint16_t*)ps_malloc((MapBottom-MapTop+1)*257*sizeof(uint16_t));
 }
 if(!table)return nullptr;
 if(!valid||bg!=lastBg||road!=lastRoad||faded!=lastFade||dimLower!=lastDim){
  for(int y=MapTop;y<=MapBottom;y++){
   uint16_t *row=table+(y-MapTop)*257;
   const uint16_t shade=blend565(bg,road,roadOpacity(y,dimLower));
   const unsigned haze=faded?forwardFade(y):0;
   const FadeRowBlend tone(bg,haze);
   row[0]=bg;
   for(int k=1;k<=256;k++){
    const auto ink=blend565(bg,shade,(k*255+128)/256);
    row[k]=haze?tone(ink):ink;
   }
  }
  lastBg=bg;lastRoad=road;lastFade=faded;lastDim=dimLower;valid=true;
 }
 return table;
}
static void __attribute__((optimize("O3"))) roadRows(uint16_t *fb,const View &v,const Raster &r,uint16_t bg,uint16_t road,int y0,int y1,int step=1,bool clearBackground=false,bool dimLower=false,const uint16_t *prepared=nullptr){
 if(!fb||step<1)return;
 bool usable=r.bytes&&r.width>0&&r.height>0&&r.mpp>0;
 CellCoverage cache; AlphaCellCache alphaCache;
 uint16_t colors[257],previous=0;bool have=false;
 for(int y=max(MapTop,y0);y<min(min(MapBottom,v.mapBottom)+1,y1);y+=step){
  uint16_t *row=fb+y*Width;
  const int alpha=roadOpacity(y,dimLower);
  if(!usable||!alpha){if(clearBackground)backgroundSpan(row,0,Width,bg);continue;}
  if(prepared){
   if(!v.fadeForward&&!dimLower){if(!have){memcpy(colors,prepared,sizeof(colors));have=true;}}
   else memcpy(colors,prepared+(y-MapTop)*257,sizeof(colors));
  }
  else{
   const uint16_t shade=blend565(bg,road,alpha);
   if(!have||shade!=previous){for(int k=0;k<=256;k++)colors[k]=blend565(bg,shade,(k*255+128)/256);previous=shade;have=true;}
  }
  int xa=discLeft[y],xb=discRight[y];float wx,wy,pixelStep;
  if(!v.row(y,xa,wx,wy,pixelStep)){if(clearBackground)backgroundSpan(row,0,Width,bg);continue;}
  float u=(wx-r.x0)/r.mpp,w=(r.y0-wy)/r.mpp;
  if(!isfinite(u)||!isfinite(w)||fabsf(u)>30000||fabsf(w)>30000){if(clearBackground)backgroundSpan(row,0,Width,bg);continue;}
  int32_t U=int32_t(u*65536),V=int32_t(w*65536);
  int32_t DU=int32_t(v.cs*pixelStep/r.mpp*65536),DV=int32_t(v.sn*pixelStep/r.mpp*65536);
  if(clearBackground){backgroundSpan(row,0,xa,bg);backgroundSpan(row,xb+1,Width,bg);}
  const unsigned haze=!prepared&&v.fadeForward?forwardFade(y):0;
  if(haze){
   const FadeRowBlend fadeColor(bg,haze);
   for(int x=xa;x<=xb;x++,U+=DU,V+=DV){
    const unsigned c=r.soft?alphaCache.sample(r,U,V):cache.sample(r,U,V);
    if(c)row[x]=fadeColor(colors[c]);
    else if(clearBackground)row[x]=bg;
   }
  }else for(int x=xa;x<=xb;x++,U+=DU,V+=DV){
   const unsigned c=r.soft?alphaCache.sample(r,U,V):cache.sample(r,U,V);
   if(clearBackground||c)row[x]=colors[c];
  }
 }
}
#undef ICE_PERSPECTIVE_COUNT
static bool clipLine(float &ax,float &ay,float &bx,float &by,float radius,int top=MapTop,int bottom=MapBottom){
 float dx=bx-ax,dy=by-ay,t0=0,t1=1;
 auto cut=[&](float p,float q){
  if(fabsf(p)<1e-7f)return q>=0;
  float t=q/p;
  if(p<0){if(t>t1)return false;if(t>t0)t0=t;}
  else{if(t<t0)return false;if(t<t1)t1=t;}return true;
 };
 if(!cut(-dx,ax+radius)||!cut(dx,465+radius-ax)||!cut(-dy,ay-top+radius)||!cut(dy,bottom+radius-ay))return false;
 float ex=ax+dx*t1,ey=ay+dy*t1;ax+=dx*t0;ay+=dy*t0;bx=ex;by=ey;return true;
}
class InkLayer {
 static constexpr int Rows=Height;
 uint8_t *mask=nullptr;
 int capacity=0;
 bool attempted=false;
 int16_t left[Rows],right[Rows];int first=Rows,last=-1;
 uint16_t *fb=nullptr,color=0,shaded[MapBottom-MapTop+1]={};bool fadeForward=false;
 int opacity=255,top=MapTop,bottom=MapBottom;uint32_t cleared=0;
 void direct(int x,int y,int a){
  a=a*opacity*fade(y)/65025;
  const uint16_t ink=fadeForward?shaded[y-MapTop]:color;
  if(a)fb[y*466+x]=a>=255?ink:blend565(fb[y*466+x],ink,a);
 }
public:
 const char *status()const{return mask?"ready":attempted?"direct_fallback":"idle";}
 uint32_t clearBytes()const{return cleared;}
 void begin(uint16_t *target,uint16_t ink,int alpha,int clipBottom=MapBottom,bool fadeNearHorizon=false,uint16_t background=0,int clipTop=MapTop){
  prepareDisc();fb=target;color=ink;opacity=max(0,min(255,alpha));cleared=0;bool fresh=false;
  const bool full=clipTop==0;
  if(top!=clipTop){free(mask);mask=nullptr;attempted=false;}
  top=clipTop;bottom=max(top,min(full?Height-1:MapBottom,clipBottom));
  fadeForward=fadeNearHorizon&&!full;
  capacity=full?Rows:MapBottom-MapTop+1;
  if(fadeForward)for(int y=MapTop;y<=bottom;y++)shaded[y-MapTop]=FadeRowBlend(background,forwardFade(y))(ink);
  if(!attempted){attempted=true;mask=(uint8_t*)ps_malloc(capacity*466);fresh=mask!=nullptr;}
  if(mask){
   if(fresh){memset(mask,0,capacity*466);cleared=capacity*466;}
   else for(int y=first;y<=last;y++)if(left[y]<=right[y]){unsigned n=right[y]-left[y]+1;memset(mask+y*466+left[y],0,n);cleared+=n;}
  }
  for(int y=0;y<capacity;y++){left[y]=466;right[y]=-1;}first=capacity;last=-1;
 }
 void __attribute__((optimize("O3"))) segment(float ax,float ay,float bx,float by,float width){
  if(!fb||!isfinite(ax)||!isfinite(ay)||!isfinite(bx)||!isfinite(by)||!isfinite(width)||width<=0)return;
  constexpr float feather=.68f,invFeather=255.f/(2.f*feather);
  const float radius=width*.5f,outer=radius+feather,inner=fmaxf(0,radius-feather);
  const float outer2=outer*outer,inner2=inner*inner;
  if(!clipLine(ax,ay,bx,by,outer,top,top==0?bottom:MapBottom))return;
  const float dx=bx-ax,dy=by-ay,length2=dx*dx+dy*dy;
  if(!isfinite(length2)||length2<.0001f)return;
  const float inv=1.f/length2;
  const int ya=max(top,(int)floorf(fminf(ay,by)-outer)),yb=min(bottom,(int)ceilf(fmaxf(ay,by)+outer));
  for(int y=ya;y<=yb;y++){
   const float sy=y+.5f;
   float t0=0,t1=1;
   if(fabsf(dy)>.0001f){float a=(sy-outer-ay)/dy,b=(sy+outer-ay)/dy;t0=fmaxf(0,fminf(a,b));t1=fminf(1,fmaxf(a,b));if(t0>t1)continue;}
   const float x0=ax+dx*t0,x1=ax+dx*t1;
   const int xa=max(int(discLeft[y]),(int)floorf(fminf(x0,x1)-outer)),xb=min(int(discRight[y]),(int)ceilf(fmaxf(x0,x1)+outer));
   if(xa>xb)continue;
   const int row=y-top;first=min(first,row);last=max(last,row);left[row]=min<int>(left[row],xa);right[row]=max<int>(right[row],xb);
   const float sy_ay=sy-ay,dyTerm=sy_ay*dy;
   uint8_t *mrow=mask?mask+row*466:nullptr;
   for(int x=xa;x<=xb;x++){
    const float px_ax=x+.5f-ax;
    float t=(px_ax*dx+dyTerm)*inv;if(t<0)t=0;else if(t>1)t=1;
    const float ex=px_ax-t*dx,ey=sy_ay-t*dy,d2=ex*ex+ey*ey;
    if(d2>=outer2)continue;
    const int a=d2<=inner2?255:int((outer-sqrtf(d2))*invFeather+.5f);
    if(mrow){if(a>mrow[x])mrow[x]=(uint8_t)a;}else direct(x,y,a);
   }
  }
 }
 void __attribute__((optimize("O3"))) finish(){
  if(!mask||!fb)return;
  for(int r=first;r<=last;r++){
   const int l=left[r],ri=right[r];
   if(l>ri)continue;
   const int y=r+top;
   const uint8_t *mrow=mask+r*466;
   uint16_t *frow=fb+y*466;
   const uint16_t ink=fadeForward?shaded[y-MapTop]:color;
   const int f=fade(y);
   if(opacity==255&&f==255){
    for(int x=l;x<=ri;x++){
     const unsigned a=mrow[x];
     if(a)frow[x]=a>=255?ink:blend565(frow[x],ink,a);
    }
   }else{
    const int scale=opacity*f;
    for(int x=l;x<=ri;x++){
     const unsigned raw=mrow[x];
     if(!raw)continue;
     const int a=(int(raw)*scale)/65025;
     if(a)frow[x]=a>=255?ink:blend565(frow[x],ink,a);
    }
   }
  }
 }
};
static InkLayer inkLayer;
}
