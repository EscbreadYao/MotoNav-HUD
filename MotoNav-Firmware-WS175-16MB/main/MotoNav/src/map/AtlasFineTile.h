#pragma once
#include <string.h>
namespace AtlasFine {
static constexpr int Size=1408, Header=1040, Bytes=Size*Size;
static constexpr int Blocks=Size/16, BlockCount=Blocks*Blocks;
static constexpr int Quads=Size/8, QuadCount=Quads*Quads;
static constexpr int HaloStride=17, HaloBlockBytes=HaloStride*HaloStride;
static constexpr size_t HaloBytes=size_t(BlockCount)*HaloBlockBytes;
static constexpr float Mpp=2400.f/Size;
struct Tile {
 uint8_t *indices=nullptr;
 uint8_t *haloPtr=nullptr;
 uint8_t *haloOwned=nullptr;
 size_t indicesCapacity=0;
 int frame=-1,profile=-1;
 unsigned revision=0,overview=0;
 uint32_t receivedAt=0;
 int32_t x=0,y=0;
 bool tiled=false,hasRoof=false;
 float scale()const{return overview?.25f*(1u<<(overview-1)):1.f;}
 uint16_t palette[2][256];
 uint8_t quadUniformBit[(QuadCount+7)/8];
};
static Tile tile;
static bool compatible(const Tile &tile,int frame,int profile){
 return tile.indices&&tile.frame==frame&&tile.profile==profile;
}
// Local always-inline 5-bit SWAR RGB565 blend (single multiply across R/G/B, matches DisplayPipeline.h).
static inline __attribute__((always_inline)) uint32_t spread565(uint16_t c){
 return (uint32_t(c)|(uint32_t(c)<<16))&0x07E0F81Fu;
}
static inline __attribute__((always_inline)) uint16_t blendSwar(uint16_t a,uint16_t b,uint32_t t5){
 if(a==b||!t5)return a;
 const uint32_t mix=((spread565(a)*(32u-t5)+spread565(b)*t5)>>5)&0x07E0F81Fu;
 return uint16_t(mix|(mix>>16));
}
// Convert flat 1408x1408 indices into 17x17 halo-padded 16x16 blocks (289 B/block),
// and populate an 8x8 (9x9 halo) quadrant uniform bitset (3,872 B SRAM) + hasRoof flag.
static void __attribute__((optimize("O3"))) prepareTiled(Tile &t){
 if(!t.indices||t.tiled)return;
 uint8_t *dstBase=nullptr;
 bool inPlace=false;
 if(t.indicesCapacity>=HaloBytes){
  dstBase=t.indices;inPlace=true;
 }else{
  if(!t.haloOwned)t.haloOwned=(uint8_t*)ps_malloc(HaloBytes);
  if(!t.haloOwned)return;
  dstBase=t.haloOwned;
 }
 uint8_t *stripe=inPlace?(uint8_t*)ps_malloc(HaloStride*Size):nullptr;
 if(inPlace&&!stripe)return;
 memset(t.quadUniformBit,0,sizeof(t.quadUniformBit));
 bool foundRoof=false;
 for(int by=Blocks-1;by>=0;by--){
  const int baseY=by*16;
  const int rowsToCopy=(baseY+HaloStride<=Size)?HaloStride:(Size-baseY);
  const uint8_t *bandSrc=nullptr;
  if(inPlace){
   memcpy(stripe,t.indices+size_t(baseY)*Size,size_t(rowsToCopy)*Size);
   if(rowsToCopy<HaloStride)memcpy(stripe+size_t(rowsToCopy)*Size,stripe+size_t(rowsToCopy-1)*Size,Size);
   bandSrc=stripe;
  }
  for(int bx=0;bx<Blocks;bx++){
   const unsigned block=unsigned(by)*Blocks+unsigned(bx);
   uint8_t *dst=dstBase+size_t(block)*HaloBlockBytes;
   const int baseX=bx*16;
   const int colsToCopy=(baseX+HaloStride<=Size)?HaloStride:(Size-baseX);
   for(int ry=0;ry<HaloStride;ry++){
    const uint8_t *srcRow=inPlace
        ?(bandSrc+size_t(ry)*Size+baseX)
        :(t.indices+size_t(min(baseY+ry,Size-1))*Size+baseX);
    uint8_t *out=dst+ry*HaloStride;
    memcpy(out,srcRow,colsToCopy);
    if(colsToCopy<HaloStride)out[HaloStride-1]=out[colsToCopy-1];
   }
   // Check each 8x8 quadrant including its 1-px right & bottom halo (9x9 bytes).
   for(int qyOff=0;qyOff<2;qyOff++){
    for(int qxOff=0;qxOff<2;qxOff++){
     const uint8_t *qp=dst+(qyOff*8)*HaloStride+(qxOff*8);
     const uint8_t first=qp[0];
     if(first==11)foundRoof=true;
     bool same=true;
     for(int ry=0;ry<9&&same;ry++){
      const uint8_t *r=qp+ry*HaloStride;
      for(int rx=0;rx<9;rx++){
       const uint8_t v=r[rx];
       if(v==11)foundRoof=true;
       if(v!=first){same=false;break;}
      }
     }
     if(same){
      const unsigned qIdx=unsigned(by*2+qyOff)*Quads+unsigned(bx*2+qxOff);
      t.quadUniformBit[qIdx>>3]|=uint8_t(1u<<(qIdx&7));
     }
    }
   }
  }
 }
 if(stripe)free(stripe);
 t.haloPtr=dstBase;
 t.hasRoof=foundRoof;
 t.tiled=true;
}
struct RowArgs {
 const uint8_t *halo;
 const uint8_t *quadUniformBit;
 const uint16_t *palette;
 uint16_t *row;
 int left,right;
 int32_t u,v,du,dv;
 uint16_t outside;
};
// M5.2: Zero-call, bounds-hoisted scanline renderer with 8x8 quadrant skip & single-unpack SWAR bilinear.
static void __attribute__((noinline,optimize("O3"))) renderHaloRow(const RowArgs *args){
 const uint8_t *const halo=args->halo;
 const uint8_t *const qbit=args->quadUniformBit;
 const uint16_t *const palette=args->palette;
 uint16_t *dst=args->row+args->left;
 uint16_t *const end=args->row+args->right;
 if(dst>end)return;
 int32_t u=args->u-32768,v=args->v-32768;
 const int32_t du=args->du,dv=args->dv;
 const int32_t span=args->right-args->left;
 const int64_t uEnd=int64_t(u)+int64_t(du)*span;
 const int64_t vEnd=int64_t(v)+int64_t(dv)*span;
 const bool allInside=
     (uint64_t(u>>16)<uint64_t(Size-1))&&(uint64_t(v>>16)<uint64_t(Size-1))&&
     (uint64_t(uEnd>>16)<uint64_t(Size-1))&&(uint64_t(vEnd>>16)<uint64_t(Size-1));
 int lastKey=-1;
 const uint8_t *quadPtr=nullptr;
 uint16_t quadColor=args->outside;
 if(allInside){
  for(;dst<=end;++dst,u+=du,v+=dv){
   const int ix=u>>16,iy=v>>16;
   const int qx=ix>>3,qy=iy>>3;
   const int key=(qy<<8)|qx;
   if(key!=lastKey){
    lastKey=key;
    const unsigned block=unsigned(qy>>1)*Blocks+unsigned(qx>>1);
    const uint8_t *qp=halo+size_t(block)*HaloBlockBytes
        +((qy&1)?(8*HaloStride):0)+((qx&1)?8:0);
    const unsigned qIdx=unsigned(qy)*Quads+unsigned(qx);
    if((qbit[qIdx>>3]>>(qIdx&7))&1){quadPtr=nullptr;quadColor=palette[qp[0]];}
    else quadPtr=qp;
   }
   if(!quadPtr){*dst=quadColor;continue;}
   const int lx=ix&7,ly=iy&7;
   const uint8_t *p=quadPtr+(ly<<4)+ly+lx;
   const uint32_t a=p[0],b=p[1],c=p[HaloStride],d=p[HaloStride+1];
   if(((a^b)|(a^c)|(a^d))==0){*dst=palette[a];continue;}
   if(a==b&&c==d){
    *dst=blendSwar(palette[a],palette[c],(uint32_t(v)>>11)&31u);
   }else if(a==c&&b==d){
    *dst=blendSwar(palette[a],palette[b],(uint32_t(u)>>11)&31u);
   }else{
    const uint32_t fx=(uint32_t(u)>>11)&31u,fy=(uint32_t(v)>>11)&31u;
    const uint32_t sa=spread565(palette[a]),sc=spread565(palette[c]);
    const uint32_t top=(a==b)?sa:(((sa*(32u-fx)+spread565(palette[b])*fx)>>5)&0x07E0F81Fu);
    const uint32_t bot=(c==d)?sc:(((sc*(32u-fx)+spread565(palette[d])*fx)>>5)&0x07E0F81Fu);
    const uint32_t mix=((top*(32u-fy)+bot*fy)>>5)&0x07E0F81Fu;
    *dst=uint16_t(mix|(mix>>16));
   }
  }
 }else{
  const uint16_t outside=args->outside;
  for(;dst<=end;++dst,u+=du,v+=dv){
   const int ix=u>>16,iy=v>>16;
   if((unsigned)ix>=unsigned(Size-1)||(unsigned)iy>=unsigned(Size-1)){
    *dst=outside;continue;
   }
   const int qx=ix>>3,qy=iy>>3;
   const int key=(qy<<8)|qx;
   if(key!=lastKey){
    lastKey=key;
    const unsigned block=unsigned(qy>>1)*Blocks+unsigned(qx>>1);
    const uint8_t *qp=halo+size_t(block)*HaloBlockBytes
        +((qy&1)?(8*HaloStride):0)+((qx&1)?8:0);
    const unsigned qIdx=unsigned(qy)*Quads+unsigned(qx);
    if((qbit[qIdx>>3]>>(qIdx&7))&1){quadPtr=nullptr;quadColor=palette[qp[0]];}
    else quadPtr=qp;
   }
   if(!quadPtr){*dst=quadColor;continue;}
   const int lx=ix&7,ly=iy&7;
   const uint8_t *p=quadPtr+(ly<<4)+ly+lx;
   const uint32_t a=p[0],b=p[1],c=p[HaloStride],d=p[HaloStride+1];
   if(((a^b)|(a^c)|(a^d))==0){*dst=palette[a];continue;}
   if(a==b&&c==d){
    *dst=blendSwar(palette[a],palette[c],(uint32_t(v)>>11)&31u);
   }else if(a==c&&b==d){
    *dst=blendSwar(palette[a],palette[b],(uint32_t(u)>>11)&31u);
   }else{
    const uint32_t fx=(uint32_t(u)>>11)&31u,fy=(uint32_t(v)>>11)&31u;
    const uint32_t sa=spread565(palette[a]),sc=spread565(palette[c]);
    const uint32_t top=(a==b)?sa:(((sa*(32u-fx)+spread565(palette[b])*fx)>>5)&0x07E0F81Fu);
    const uint32_t bot=(c==d)?sc:(((sc*(32u-fx)+spread565(palette[d])*fx)>>5)&0x07E0F81Fu);
    const uint32_t mix=((top*(32u-fy)+bot*fy)>>5)&0x07E0F81Fu;
    *dst=uint16_t(mix|(mix>>16));
   }
  }
 }
}
static inline uint16_t sample(const Tile &tile,int u,int v,const uint16_t *palette,uint16_t outside){
 u-=32768;v-=32768;
 const int x=u>>16,y=v>>16;
 if((unsigned)x>=Size-1||(unsigned)y>=Size-1)return outside;
 int a,b,c,d;
 if(tile.tiled&&tile.haloPtr){
  const unsigned block=unsigned(y>>4)*Blocks+unsigned(x>>4);
  const uint8_t *p=tile.haloPtr+size_t(block)*HaloBlockBytes+((y&15)<<4)+(y&15)+(x&15);
  a=p[0];b=p[1];c=p[HaloStride];d=p[HaloStride+1];
 }else{
  const uint8_t *p=tile.indices+y*Size+x;
  a=p[0];b=p[1];c=p[Size];d=p[Size+1];
 }
 if(a==b&&a==c&&a==d)return palette[a];
 const uint32_t fx=(uint32_t(u)>>11)&31u,fy=(uint32_t(v)>>11)&31u;
 const uint32_t sa=spread565(palette[a]),sc=spread565(palette[c]);
 const uint32_t top=(a==b)?sa:(((sa*(32u-fx)+spread565(palette[b])*fx)>>5)&0x07E0F81Fu);
 const uint32_t bot=(c==d)?sc:(((sc*(32u-fx)+spread565(palette[d])*fx)>>5)&0x07E0F81Fu);
 const uint32_t mix=((top*(32u-fy)+bot*fy)>>5)&0x07E0F81Fu;
 return uint16_t(mix|(mix>>16));
}
}
