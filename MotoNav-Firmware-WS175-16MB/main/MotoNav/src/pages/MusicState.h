#pragma once
#include "../../LyricsWire.h"
#include "../../CoverWire.h"
#include "../../LyricsReturnInput.h"
LyricsWire::State androidLyrics;
uint32_t lyricsAskAt=0;
uint32_t lyricsScrollAt=0;
static constexpr uint32_t LYRICS_SCROLL_MS=420;
static constexpr int LYRICS_SCROLL_PX=42;
int musicFavorite=-1;
uint32_t musicFavoriteNoticeUntil=0,musicFavoriteTapAt=0;
uint16_t *coverBuf=nullptr;
bool coverValid=false;
uint32_t coverRevision=0,musicDuration=0,musicPos=0,musicPosAt=0;
int musicVolume=-1;
bool musicVolumeDragging=false;
uint32_t musicVolumeHudUntil=0;
int pendingPhoneVolume=-1;
uint32_t phoneVolumeSentAt=0;
uint32_t musicDisplayedSecond=UINT32_MAX;
float vinylAngle=0;
uint32_t vinylAt=0;
void clearLyricsImage(){auto &im=imgs[12];im.showW=im.showH=0;im.recvId=-1;im.recvMask=im.recvParts=0;lyricsScrollAt=0;}
void musicSessionReset(){
  androidLyrics.end();clearLyricsImage();lyricsAskAt=0;
  musicFavorite=-1;musicFavoriteNoticeUntil=musicFavoriteTapAt=0;
  coverValid=false;++coverRevision;musicDuration=musicPos=0;musicVolume=-1;
  musicVolumeDragging=false;pendingPhoneVolume=-1;musicVolumeHudUntil=0;
  musicDisplayedSecond=UINT32_MAX;
}
bool musicStatusCommand(const char *s){
 if(strncmp(s,"#Z,",3))return false;
 int have=0,play=0,actions=0,duration=0,pos=0;
 int count=sscanf(s,"#Z,%d,%d,%d,%d,%d",&have,&play,&actions,&duration,&pos);
 if(count>=3){
  if(!hidMusicMode){
   bool h=have!=0,p=play!=0;
   if(h!=musicHave||p!=musicPlaying)musicDirty=true;
   musicHave=h;musicPlaying=p;musicActions=actions&7;
  }
  if(count>=5){
   uint32_t d=duration>0?uint32_t(duration):0;
   if(d!=musicDuration)musicDirty=true;
   musicDuration=d;musicPos=pos>0?uint32_t(pos):0;musicPosAt=millis();
  }
 }
 return true;
}
bool musicExtraCommand(const char *s){
  if(!s)return false;
  if(musicStatusCommand(s))return true;
  if(!strncmp(s,"#FAV,",5)){
    int value=-1,used=0;
    if(sscanf(s,"#FAV,%d%n",&value,&used)==1&&!s[used]&&value>=-1&&value<=4){
      if(musicFavorite!=value){musicFavorite=value;musicFavoriteNoticeUntil=(value==0||value==1)?0:millis()+2500;musicDirty=true;}
    }
    return true;
  }
  if(!strncmp(s,"#ALY,",5)){
    if(bleConnected&&bleAuthed&&!hidMusicMode&&androidLyrics.header(s)){
      if(androidLyrics.status==1){
        auto &im=imgs[12];im.recvId=-1;im.recvMask=im.recvParts=0;
      }else{
        clearLyricsImage();musicDirty=true;
      }
    }
    return true;
  }
  if(!strcmp(s,"#ZCOV,0")){if(coverValid){coverValid=false;++coverRevision;musicDirty=true;}return true;}
  if(!strncmp(s,"#MV,",4)){
    int value=-1,used=0;
    if(sscanf(s,"#MV,%d%n",&value,&used)==1&&!s[used]&&value>=0&&value<=100&&!musicVolumeDragging&&musicVolume!=value){musicVolume=value;musicDirty=true;}
    return true;
  }
  return false;
}
