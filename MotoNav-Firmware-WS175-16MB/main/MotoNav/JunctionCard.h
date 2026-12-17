#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// Portable receiver; no JPEG decoder or work proportional to the base-map size.
class JunctionCard {
public:
  static constexpr unsigned MaxW=280, MaxH=152, Header=52;
  static constexpr unsigned Capacity=Header+((MaxW+1)/2)*MaxH;
  uint8_t *receiving=nullptr,*shown=nullptr;
  uint32_t generation=0,expires=0;
  unsigned width=0,height=0;
  bool armed=false,ready=false;
  uint8_t transfer=0;
  unsigned parts=0,stride=0,got=0,total=0;
  uint8_t mask[32]{};
  uint32_t validated=0,rejected=0;
  static unsigned u16(const uint8_t*p){return p[0]|unsigned(p[1])<<8;}
  static uint32_t u32(const uint8_t*p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
  bool available()const{return receiving && shown;}
  bool live(uint32_t now)const{return armed && int32_t(now-expires)<0;}
  bool visible(uint32_t now)const{return ready && live(now);}
  void reset(){armed=ready=false;parts=stride=got=total=0;memset(mask,0,sizeof(mask));}
  bool control(uint32_t g,int mode,uint32_t now){
    if(!available() || !g || mode<0 || mode>2)return false;
    if(mode==1){reset();generation=g;armed=true;expires=now+7000;return true;}
    if(g!=generation || !live(now))return false;
    if(mode==0){reset();return true;}
    expires=now+7000;return true;
  }
  static uint32_t crc(const uint8_t *data,unsigned len){
    uint32_t c=0xffffffff;
    for(unsigned i=0;i<len;i++)if(i<16 || i>=20){
      c^=data[i];for(int bit=0;bit<8;bit++)c=(c>>1)^(0xedb88320U & (0U-(c&1)));
    }
    return c^0xffffffff;
  }
  // 1 means a complete valid image (ACK), 0 pending, -1 invalid.
  int receive(const uint8_t*d,unsigned len,uint32_t now){
    if(!available() || !live(now) || len<=15 || d[0]!='M' || d[1]!=5)return -1;
    unsigned id=d[2],np=u16(d+3),seq=u16(d+5),size=u32(d+7),off=u32(d+11),n=len-15;
    if(id!=(generation&255) || !np || np>256 || seq>=np || size<Header || size>Capacity || off>=size || n>size-off)return -1;
    if(ready && transfer==id && total==size && parts==np)return 1;
    if(seq==0){
      if(off!=0 || n<Header || d[15]!='J' || d[16]!='C' || d[17]!=1 || d[18]!=0 || u32(d+19)!=generation)return -1;
      if(!(transfer==id && parts==np && stride==n && total==size && (mask[0]&1))){
        transfer=id;parts=np;stride=n;total=size;got=0;memset(mask,0,sizeof(mask));
      }
      if((size+stride-1)/stride!=np){parts=0;return -1;}
    }
    if(!parts || np!=parts || size!=total || id!=transfer || off!=seq*stride || n!=(size-off<stride?size-off:stride))return -1;
    if(!(mask[seq>>3]&(1U<<(seq&7)))){memcpy(receiving+off,d+15,n);mask[seq>>3]|=1U<<(seq&7);got++;}
    if(got!=parts)return 0;
    unsigned w=u16(receiving+8),h=u16(receiving+10);
    if(!w || w>MaxW || !h || h>MaxH || total!=Header+((w+1)/2)*h || u16(receiving+12)!=12 ||
       u16(receiving+14)!=0 || u32(receiving+4)!=generation || crc(receiving,total)!=u32(receiving+16)){
      parts=got=0;rejected++;return -1;
    }
    uint8_t*t=shown;shown=receiving;receiving=t;width=w;height=h;ready=true;expires=now+7000;validated++;return 1;
  }
  uint16_t pixel(unsigned x,unsigned y)const{
    uint8_t v=shown[Header+y*((width+1)/2)+(x>>1)];unsigned k=(x&1)?v&15:v>>4;
    return uint16_t(u16(shown+20+2*k));
  }
  void blit(uint16_t *dst,unsigned pitch)const{
    uint16_t palette[16];for(unsigned k=0;k<16;k++)palette[k]=u16(shown+20+2*k);
    for(unsigned y=0;y<height;y++){
      const uint8_t *src=shown+Header+y*((width+1)/2);uint16_t *row=dst+y*pitch;
      unsigned x=0;for(;x+1<width;x+=2){uint8_t v=*src++;row[x]=palette[v>>4];row[x+1]=palette[v&15];}
      if(x<width)row[x]=palette[*src>>4];
    }
  }
};
