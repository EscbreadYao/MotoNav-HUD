#pragma once
#include <stdint.h>
#include <stddef.h>
namespace MusicScene {
// Compare visible data, not packet IDs or the fact that a redraw was requested.
// A 64-bit digest is used only for avoiding redundant UI work, never security.
inline uint64_t bitmap(const uint8_t *data,int w,int h){
 if(!data||w<=0||h<=0)return 0;
 uint64_t v=14695981039346656037ull;
 size_t bytes=size_t((w+1)/2)*h;
 for(size_t i=0;i<bytes;++i){v^=data[i];v*=1099511628211ull;}
 return v;
}
struct Key {
 uint64_t title=0,artist=0;
 uint32_t cover=0,duration=0,entered=0;
 // pressed is a per-control bit mask so separate windows can commit separately.
 int titleW=0,titleH=0,artistW=0,artistH=0,pressed=0,favorite=0,noticeFavorite=-1,volume=0,orientation=0;
 bool linked=false,have=false,playing=false,hud=false,notice=false,coverValid=false;
 bool operator==(const Key &o)const {
  return title==o.title&&artist==o.artist&&cover==o.cover&&duration==o.duration&&entered==o.entered&&
    titleW==o.titleW&&titleH==o.titleH&&artistW==o.artistW&&artistH==o.artistH&&pressed==o.pressed&&
    favorite==o.favorite&&noticeFavorite==o.noticeFavorite&&volume==o.volume&&orientation==o.orientation&&linked==o.linked&&have==o.have&&
    playing==o.playing&&hud==o.hud&&notice==o.notice&&coverValid==o.coverValid;
 }
};
enum Patch : unsigned {None=0,Bottom=1,Previous=2,Next=4,Favorite=8,Full=16};
inline unsigned patches(const Key &shown,const Key &want){
 if(shown==want)return None;
 if(shown.cover!=want.cover||shown.coverValid!=want.coverValid||shown.entered!=want.entered||
    shown.orientation!=want.orientation||shown.linked!=want.linked||shown.have!=want.have||
    shown.playing!=want.playing||shown.hud||want.hud||shown.volume!=want.volume||
    ((shown.pressed^want.pressed)&2))return Full;
 unsigned result=None;
 if(shown.title!=want.title||shown.artist!=want.artist||shown.titleW!=want.titleW||shown.titleH!=want.titleH||
    shown.artistW!=want.artistW||shown.artistH!=want.artistH||shown.duration!=want.duration||
    shown.notice!=want.notice||shown.noticeFavorite!=want.noticeFavorite)result|=Bottom;
 int pressed=shown.pressed^want.pressed;
 if(pressed&1)result|=Previous;
 if(pressed&4)result|=Next;
 if((pressed&8)||shown.favorite!=want.favorite)result|=Favorite;
 return result?result:Full;
}
// Update only the fields whose pixels were actually submitted. Other changes
// remain pending, and can be replaced by newer data before their window runs.
inline void commit(Key &shown,const Key &want,unsigned patch){
 if(patch==Bottom){
  shown.title=want.title;shown.artist=want.artist;shown.titleW=want.titleW;shown.titleH=want.titleH;
  shown.artistW=want.artistW;shown.artistH=want.artistH;shown.duration=want.duration;
  shown.notice=want.notice;shown.noticeFavorite=want.noticeFavorite;
 }else{
  int bit=patch==Previous?1:patch==Next?4:patch==Favorite?8:0;
  shown.pressed=(shown.pressed&~bit)|(want.pressed&bit);
  if(patch==Favorite)shown.favorite=want.favorite;
 }
}
}
