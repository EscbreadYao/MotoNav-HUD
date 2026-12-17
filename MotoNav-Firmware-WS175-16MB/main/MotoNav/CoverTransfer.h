#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "CoverWire.h"
namespace CoverTransfer {
enum Result {Invalid,Accepted,Complete,AlreadyComplete};
struct Receiver {
 uint8_t *bytes=nullptr;uint8_t id=0;uint16_t parts=0,got=0,payload=0;
 uint32_t total=0;bool active=false,done=false;uint8_t mask[512]{};
 void reset(){active=done=false;parts=got=payload=0;total=0;memset(mask,0,sizeof(mask));}
 Result packet(const uint8_t *d,size_t n){
  if(!bytes||!d||n<=15||n>512||d[0]!='M'||d[1]!=6)return Invalid;
  uint16_t count=CoverWire::u16(d+3),seq=CoverWire::u16(d+5);
  uint32_t size=CoverWire::u32(d+7),offset=CoverWire::u32(d+11);
  if(!count||count>4096||seq>=count||!size||size>CoverWire::MaxWire||offset>=size)return Invalid;
  size_t len=n-15;
  if(!active||id!=d[2]||total!=size||parts!=count){
   // The producer emits part zero first; reject incomplete old tails rather
   // than guessing their stride or accepting overlapping chunks.
   if(seq||offset||count!=(size+len-1)/len)return Invalid;
   reset();active=true;id=d[2];parts=count;total=size;payload=len;
  }
  if(offset!=uint32_t(seq)*payload||len!=(seq+1==parts?total-offset:payload)||len>total-offset)return Invalid;
  if(done)return AlreadyComplete;
  uint8_t bit=uint8_t(1u<<(seq&7));
  if(mask[seq>>3]&bit){
   return memcmp(bytes+offset,d+15,len)==0?Accepted:Invalid;
  }
  memcpy(bytes+offset,d+15,len);mask[seq>>3]|=bit;++got;
  return got==parts?Complete:Accepted;
 }
};
}
