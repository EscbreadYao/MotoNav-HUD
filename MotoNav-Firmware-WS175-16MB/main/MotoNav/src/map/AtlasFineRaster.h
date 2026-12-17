#pragma once
#include "AtlasFineTile.h"

namespace AtlasFine {
static bool magic(const uint8_t *p,uint32_t len){
 return len>Header&&p[0]=='A'&&p[1]=='T'&&p[2]=='X'&&p[3]=='1';
}

// M5.2: Compile inflate at -O2 and perform single-pass verified inflate (cuts ~560 ms tile stall by ~65%).
static bool __attribute__((noinline,optimize("O2"))) inflate(
    const uint8_t *data,size_t length,uint8_t *out,bool verifyOnly){
 size_t consumed=0,produced=0;
 const size_t capacity=verifyOnly?TINFL_LZ_DICT_SIZE:Bytes;
 tinfl_init(viceInflater);
 tinfl_status status;
 do {
  size_t input=length-consumed,output=capacity;
  status=tinfl_decompress(viceInflater,data+consumed,&input,out,out,&output,
    TINFL_FLAG_PARSE_ZLIB_HEADER|(verifyOnly?0:TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF));
  consumed+=input;produced+=output;
 } while(verifyOnly&&status==TINFL_STATUS_HAS_MORE_OUTPUT&&produced<Bytes);
 return status==TINFL_STATUS_DONE&&consumed==length&&produced==Bytes;
}
static bool __attribute__((noinline,optimize("Oz"))) accept(const uint8_t *p,uint32_t len){
 const unsigned overview=p[15];
 if(!atlasStyle(themeIdx)||p[14]!=(themeIdx==ST_ATLAS_FULL)||len>480000||
     (overview&&(overview>10||themeIdx!=ST_ATLAS_FLAT||len>90000)))return false;
 const auto *data=p+Header;
 const size_t length=len-Header;
 // Fast 2-byte zlib header sanity check before overwriting tile.indices.
 if(length<6||(data[0]&0x0F)!=8||(((unsigned(data[0])<<8)|data[1])%31)!=0)return false;
 if(!viceInflater)viceInflater=(tinfl_decompressor*)malloc(sizeof(tinfl_decompressor));
 if(!viceInflater)return false;
 if(!tile.indices){
  if(!rasterValid){free(rasterBackBuf);rasterBackBuf=nullptr;free(rasterBuf);rasterBuf=nullptr;rasterAllocatedBytes=0;}
  tile.indices=(uint8_t*)ps_malloc(HaloBytes);
  tile.indicesCapacity=tile.indices?HaloBytes:0;
  if(!tile.indices)return false;
 }
 tile.frame=-1;tile.tiled=false;tile.hasRoof=false;
 if(!inflate(data,length,tile.indices,false))return false;
 prepareTiled(tile);
 tile.frame=rasterU16(p+4);tile.x=rd32(p+6);tile.y=rd32(p+10);tile.profile=p[14];
 for(int n=0;n<512;n++)tile.palette[n>>8][n&255]=rasterU16(p+16+n*2);
 tile.revision++;tile.overview=overview;tile.receivedAt=millis();
 rasterValid=false;rasterBackValid=false;rasterAt=millis();
 free(rasterBuf);rasterBuf=nullptr;free(rasterBackBuf);rasterBackBuf=nullptr;
 rasterAllocatedBytes=0;rasterViceValid=false;rasterVice=nullptr;vicePatchData=nullptr;
 return true;
}
static void release(){
 free(tile.indices);tile.indices=nullptr;tile.indicesCapacity=0;
 free(tile.haloOwned);tile.haloOwned=nullptr;tile.haloPtr=nullptr;
 tile.frame=-1;tile.tiled=false;
}
}
