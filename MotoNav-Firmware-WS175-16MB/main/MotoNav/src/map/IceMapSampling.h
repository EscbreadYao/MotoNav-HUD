#pragma once
namespace IceMap {
// Only catalogue existing source categories. No geometry or colour is invented.
static unsigned uniformTiles(const uint8_t *buf,int w,int h,int bw,uint8_t *out,unsigned capacity){
 if(!buf||w<1||h<1||bw!=(w+15)/16)return 0;
 unsigned count=bw*((h+15)/16);if(count>capacity)return 0;
 for(unsigned block=0;block<count;block++){
  const uint8_t *p=buf+block*128;unsigned first=p[0];uint8_t value=16;
  if((first&15)==(first>>4)){
   value=first&15;
   for(int k=1;k<128;k++)if(p[k]!=first){value=16;break;}
  }
  out[block]=value;
 }
 return count;
}
static inline __attribute__((always_inline)) unsigned packedAt(int x,int y,const uint8_t *buf,int w,int h,int bw){
 if((unsigned)x>=(unsigned)w||(unsigned)y>=(unsigned)h)return 0;
 unsigned k=(((y>>4)*bw+(x>>4))<<8)|((y&15)<<4)|(x&15);
 unsigned v=buf[k>>1];return (k&1)?v>>4:v&15;
}
static inline __attribute__((always_inline)) uint16_t packedSample(int32_t U,int32_t V,const uint16_t *palette,const uint8_t *buf,int w,int h,int bw,const uint8_t *uniform=nullptr,unsigned tileCount=0){
 U-=32768;V-=32768;int x=U>>16,y=V>>16;unsigned a,b,c,d;
 if((unsigned)x<(unsigned)(w-1)&&(unsigned)y<(unsigned)(h-1)&&(x&15)!=15&&(y&15)!=15){
  unsigned block=(y>>4)*bw+(x>>4);
  if(uniform&&block<tileCount&&uniform[block]<16)return palette[uniform[block]];
  unsigned k=((block<<8)|((y&15)<<4)|(x&15));
  const uint8_t *p=buf+(k>>1);unsigned t=p[0],v=p[8];
  if(x&1){a=t>>4;b=p[1]&15;c=v>>4;d=p[9]&15;}
  else{a=t&15;b=t>>4;c=v&15;d=v>>4;}
 }else{a=packedAt(x,y,buf,w,h,bw);b=packedAt(x+1,y,buf,w,h,bw);c=packedAt(x,y+1,buf,w,h,bw);d=packedAt(x+1,y+1,buf,w,h,bw);}
 if(a==b&&a==c&&a==d)return palette[a];
 unsigned fx=(U>>8)&255,fy=(V>>8)&255;
 return blendF(blendF(palette[a],palette[b],fx),blendF(palette[c],palette[d],fx),fy);
}
template<class Read> static uint16_t classifiedSample(int32_t U,int32_t V,const uint16_t *palette,Read read){
 U-=32768;V-=32768;int x=U>>16,y=V>>16;
 unsigned a=read(x,y),b=read(x+1,y),c=read(x,y+1),d=read(x+1,y+1);
 if(a==b&&a==c&&a==d)return palette[a&15];
 int fx=(U>>8)&255,fy=(V>>8)&255;
 return blendF(blendF(palette[a&15],palette[b&15],fx),blendF(palette[c&15],palette[d&15],fx),fy);
}
}
