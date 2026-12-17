#pragma once
#include <stddef.h>
#include <stdint.h>
// Pure wire validation; no display state changes until the entire image is decoded.
namespace CoverWire {
constexpr size_t MaxSide=180, MaxWire=48*1024, MaxRaw=MaxSide*MaxSide*2;
inline uint16_t u16(const uint8_t*d){return uint16_t(d[0])|(uint16_t(d[1])<<8);}
inline uint32_t u32(const uint8_t*d){return uint32_t(u16(d))|(uint32_t(u16(d+2))<<16);}
struct Header {unsigned w,h;uint16_t flags;size_t header,raw;bool rgb;};
inline bool header(const uint8_t*d,size_t n,Header&v){
 if(!d||n<10||n>MaxWire)return false;
 v.w=u16(d);v.h=u16(d+2);v.flags=u16(d+4);
 if(!v.w||!v.h||v.w>MaxSide||v.h>MaxSide)return false;
 v.rgb=v.flags==0x4000||v.flags==0x6000;
 if(!v.rgb&&v.flags!=0xa000)return false;
 v.header=v.rgb?10:42;if(n<=v.header)return false;
 v.raw=u32(d+(v.rgb?6:38));
 return v.rgb?(v.raw==v.w*v.h*2):v.raw>0&&v.raw<=v.w*v.h*2;
}
// Inflate must validate zlib checksum, exact input consumption and exact output length.
template<class Inflate> bool decode(const uint8_t*d,size_t n,const Header&v,uint8_t*scratch,uint16_t*pixels,Inflate inflate){
 if(!scratch||!pixels)return false;
 if(v.flags&0x2000){if(!inflate(d+v.header,n-v.header,scratch,v.raw))return false;}
 else {if(n-v.header!=v.raw)return false;for(size_t i=0;i<v.raw;++i)scratch[i]=d[v.header+i];}
 size_t count=v.w*v.h;
 if(v.rgb){for(size_t i=0;i<count;++i)pixels[i]=u16(scratch+i*2);return true;}
 size_t pos=0,out=0;
 while(pos<v.raw){
   uint8_t tag=scratch[pos++];size_t run=(tag>>4)+1;
   if(run==16){if(pos==v.raw)return false;run+=scratch[pos++];}
   if(run>count-out)return false;
   uint16_t c=u16(d+6+(tag&15)*2);while(run--)pixels[out++]=c;
 }
 return out==count;
}
inline uint16_t sample(const uint16_t*p,unsigned w,unsigned h,unsigned x,unsigned y,unsigned dw,unsigned dh){
 // Edge-aligned interpolation; channel arithmetic cannot bleed into neighbouring channels.
 unsigned sx=dw>1?x*(w-1)*256/(dw-1):0,sy=dh>1?y*(h-1)*256/(dh-1):0;
 unsigned ix=sx>>8,iy=sy>>8,jx=ix+1<w?ix+1:ix,jy=iy+1<h?iy+1:iy;
 unsigned fx=sx&255,fy=sy&255;uint16_t out=0;
 for(unsigned c=0;c<3;++c){unsigned shift=c==0?11:c==1?5:0,mask=c==1?63:31;
  unsigned a=(p[iy*w+ix]>>shift)&mask,b=(p[iy*w+jx]>>shift)&mask;
  unsigned e=(p[jy*w+ix]>>shift)&mask,f=(p[jy*w+jx]>>shift)&mask;
  unsigned v=((a*(256-fx)+b*fx)*(256-fy)+(e*(256-fx)+f*fx)*fy+32768)>>16;
  out|=v<<shift;
 }return out;
}
}
