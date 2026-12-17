#pragma once
#include "../../VinylRender.h"
#include "../../FrostedControl.h"
#include "../../VinylRefresh.h"
#include "../../MusicScene.h"
bool musicPartialSupported();
bool musicDisplayIdle();
bool flushPartialNonBlocking(const uint16_t*,int16_t,int16_t,uint16_t,uint16_t);
extern bool dragging;
void dragAbort();
// Rendering and hit testing share one layout in canvas coordinates.
constexpr int MUSIC_CONTROL_Y=MusicLayout::ControlY,MUSIC_CONTROL_SPACING=MusicLayout::ControlSpacing;
constexpr int MUSIC_CONTROL_RADIUS=MusicLayout::ControlRadius,MUSIC_CONTROL_HIT_RADIUS=MusicLayout::ControlHitRadius;
int musicControlX(int index){return CX+(index-1)*MUSIC_CONTROL_SPACING;}
int musicControlY(int index){return index==1?MusicLayout::DiscY:MUSIC_CONTROL_Y;}
int musicCanvasButtonAt(int x,int y){
 for(int i=0;i<3;++i){int dx=x-musicControlX(i),dy=y-musicControlY(i);
  int hr=i==1?42:MUSIC_CONTROL_HIT_RADIUS;
  if(dx*dx+dy*dy<=hr*hr)return i;
 }
 return -1;
}
bool musicTitleAt(int x,int y){auto m=MusicLayout::metadata(imgs[5].showH,imgs[6].showH);return x>=95&&x<=371&&y>=m.titleY-8&&y<m.artistY;}
bool musicLyricsEntryAt(int x,int y){
 auto m=MusicLayout::metadata(imgs[5].showH,imgs[6].showH);
 return x>=70&&x<=396&&y>=m.titleY-14&&y<=MusicLayout::TimeY+24;
}
bool phoneVolumeAt(int x,int y){int dx=x-CX,dy=y-CX;return musicCanvasButtonAt(x,y)<0&&x<=115&&abs(dy)<=100&&dx*dx+dy*dy>=150*150;}
int phoneVolumeAtPoint(int x,int y){
 float angle=atan2f(float(x-CX),float(CX-y));if(angle<0)angle+=2*PI;
 return constrain(int(lroundf((angle/(2*PI)-0.68f)/0.14f*100)),0,100);
}
uint16_t *musicBackground=nullptr,*vinylMaterial=nullptr;
uint16_t *musicGlassScratch=nullptr;
uint32_t musicBackgroundRevision=UINT32_MAX;
VinylRender::Motion vinylMotion;
VinylRefresh::FrameClock musicFrameClock;
uint32_t musicFullDraws=0,musicLocalDraws=0,musicTimeDraws=0,musicRenderUs=0,musicRenderMaxUs=0;
uint32_t musicRedundantDraws=0;
uint32_t musicUiDraws=0,musicBottomDraws=0,musicControlDraws=0;
uint32_t musicUiMaxUs=0,musicFullMaxUs=0,musicLocalMaxUs=0;
MusicScene::Key musicLastScene;
bool musicSceneKnown=false;
MusicScene::Key musicSceneKey(){
 MusicScene::Key k;
 k.title=MusicScene::bitmap(imgs[5].show,imgs[5].showW,imgs[5].showH);
 k.artist=MusicScene::bitmap(imgs[6].show,imgs[6].showW,imgs[6].showH);
 k.titleW=imgs[5].showW;k.titleH=imgs[5].showH;k.artistW=imgs[6].showW;k.artistH=imgs[6].showH;
 k.cover=coverRevision;k.coverValid=coverValid;k.duration=musicDuration;k.entered=pageAt;
 k.linked=bleConnected&&bleAuthed;k.have=musicHave;k.playing=musicPlaying;
 k.pressed=musicPressed>=0&&musicPressed<4?(1<<musicPressed):0;k.favorite=musicFavorite;
 k.hud=musicVolumeDragging||int32_t(musicVolumeHudUntil-millis())>0;
 k.volume=k.hud?musicVolume:0;
 k.notice=musicFavoriteNoticeUntil&&int32_t(musicFavoriteNoticeUntil-millis())>0;
 k.noticeFavorite=k.notice?musicFavorite:-1;
 // Changes in arbitrary-angle rotation must still repaint the complete scene.
 k.orientation=rotFree?int(lroundf(atan2f(rotSinF,rotCosF)*180.0f/PI)):screenRot*90;
 return k;
}
uint32_t musicRenderMeasured(uint32_t start){uint32_t us=micros()-start;musicRenderUs+=us;if(us>musicRenderMaxUs)musicRenderMaxUs=us;return us;}
bool drawMusicRotation(){
 if(!musicPartialSupported()||!musicDisplayIdle())return false;
 const auto r=VinylRefresh::Label;auto *fb=gfx->getFramebuffer();
 uint32_t start=micros();
 VinylRefresh::copy(fb,flushSrc,LCD_WIDTH,r);
 VinylRender::label(fb,LCD_WIDTH,LCD_HEIGHT,CX,MusicLayout::DiscY,coverValid?coverBuf:nullptr,vinylMotion.angle,vinylMaterial);
 bool queued=flushPartialNonBlocking(fb,r.x,r.y,r.w,r.h);
 if(queued){++musicLocalDraws;uint32_t us=musicRenderMeasured(start);if(us>musicLocalMaxUs)musicLocalMaxUs=us;}
 return queued;
}
uint32_t musicSecond(uint32_t now){
 uint32_t pos=musicPos;if(bleConnected&&bleAuthed&&musicPlaying)pos+=uint32_t(now-musicPosAt)/1000;
 return min(pos,musicDuration);
}
void drawMusicTime(uint32_t second){
 if(musicDuration){
  char time[32];snprintf(time,sizeof(time),"%lu:%02lu / %lu:%02lu",(unsigned long)(second/60),(unsigned long)(second%60),(unsigned long)(musicDuration/60),(unsigned long)(musicDuration%60));
  printCentered(time,CX,MusicLayout::TimeY,MusicLayout::TimeSize,C_WHITE);
 }else printCentered("点歌名查看歌词",CX,MusicLayout::TimeY,1,C_GREY);
}
bool drawMusicTimeOnly(uint32_t second){
 if(!musicBackground||!musicPartialSupported()||!musicDisplayIdle())return false;
 uint32_t start=micros();auto r=VinylRefresh::Time;auto *fb=gfx->getFramebuffer();
 VinylRefresh::copy(fb,musicBackground,LCD_WIDTH,r);drawMusicTime(second);
 if(!flushPartialNonBlocking(fb,r.x,r.y,r.w,r.h))return false;
 musicDisplayedSecond=second;++musicTimeDraws;musicRenderMeasured(start);return true;
}
void __attribute__((optimize("O3"))) drawMusicBackground(){
 uint16_t *fb=gfx->getFramebuffer();if(!fb){gfx->fillScreen(C_BLACK);return;}
 if(!musicBackground)musicBackground=(uint16_t*)ps_malloc(LCD_WIDTH*LCD_HEIGHT*2);
 if(musicBackground){
  if(musicBackgroundRevision!=coverRevision){VinylRender::background(coverValid?coverBuf:nullptr,musicBackground,LCD_WIDTH,LCD_HEIGHT);musicBackgroundRevision=coverRevision;}
  memcpy(fb,musicBackground,LCD_WIDTH*LCD_HEIGHT*2);
 }else VinylRender::background(coverValid?coverBuf:nullptr,fb,LCD_WIDTH,LCD_HEIGHT);
}
void drawPhoneVolume(){
 // Left-edge volume arc removed; only show center HUD briefly during vertical-swipe volume changes.
 bool active=musicVolumeDragging||(int32_t(musicVolumeHudUntil-millis())>0);
 if(active){
  gfx->fillRoundRect(175,175,116,116,18,0x0821);gfx->drawRoundRect(175,175,116,116,18,0x2965);
  printCentered("手机音量",CX,190,1,C_CYAN);
  String label=musicVolume>=0?(String(musicVolume)+"%"):(musicAck==12?"VOL +":"VOL -");
  printCentered(label,CX,222,3,C_WHITE);
  gfx->fillRoundRect(190,265,86,6,3,0x2965);
  if(musicVolume>0)gfx->fillRoundRect(190,265,86*musicVolume/100,6,3,C_CYAN);
 }
}
static inline uint16_t musicBlend565(uint16_t bg,uint16_t fg,int a){
 if(a<=0)return bg;if(a>=255)return fg;
 const int inv=255-a;
 return uint16_t((((((bg>>11)&31)*inv+((fg>>11)&31)*a+127)/255)<<11)
  |(((((bg>>5)&63)*inv+((fg>>5)&63)*a+127)/255)<<5)
  |((((bg&31)*inv+(fg&31)*a+127)/255)));
}
static void __attribute__((optimize("O3"))) musicAaCapsule(uint16_t *fb,float x0,float y0,float x1,float y1,float r,uint16_t col){
 if(!fb)return;
 const float pad=r+1.5f;
 const int minX=max(0,(int)floorf(fminf(x0,x1)-pad)),maxX=min(LCD_WIDTH-1,(int)ceilf(fmaxf(x0,x1)+pad));
 const int minY=max(0,(int)floorf(fminf(y0,y1)-pad)),maxY=min(LCD_HEIGHT-1,(int)ceilf(fmaxf(y0,y1)+pad));
 const float vx=x1-x0,vy=y1-y0,len2=vx*vx+vy*vy,invLen2=len2>1e-5f?1.0f/len2:0.0f;
 for(int y=minY;y<=maxY;++y){
  uint16_t *row=fb+y*LCD_WIDTH;
  const float py=float(y)+0.5f;
  for(int x=minX;x<=maxX;++x){
   const float px=float(x)+0.5f;
   float t=((px-x0)*vx+(py-y0)*vy)*invLen2;
   if(t<0.0f)t=0.0f;else if(t>1.0f)t=1.0f;
   const float dx=px-(x0+t*vx),dy=py-(y0+t*vy);
   const float sd=sqrtf(dx*dx+dy*dy)-r;
   if(sd<0.65f){
    const int a=sd<=-0.65f?255:int((0.65f-sd)*(255.0f/1.3f)+0.5f);
    row[x]=musicBlend565(row[x],col,a);
   }
  }
 }
}
static inline float musicTriSdf(float px,float py,float x0,float y0,float x1,float y1,float x2,float y2){
 float ex0=x1-x0,ey0=y1-y0,ex1=x2-x1,ey1=y2-y1,ex2=x0-x2,ey2=y0-y2;
 float area=ex0*(y2-y0)-ey0*(x2-x0);
 float sgn=area>=0.0f?1.0f:-1.0f;
 float l0=1.0f/fmaxf(1e-4f,hypotf(ex0,ey0));
 float l1=1.0f/fmaxf(1e-4f,hypotf(ex1,ey1));
 float l2=1.0f/fmaxf(1e-4f,hypotf(ex2,ey2));
 float d0=((px-x0)*ey0-(py-y0)*ex0)*sgn*l0;
 float d1=((px-x1)*ey1-(py-y1)*ex1)*sgn*l1;
 float d2=((px-x2)*ey2-(py-y2)*ex2)*sgn*l2;
 return fmaxf(d0,fmaxf(d1,d2));
}
static void __attribute__((optimize("O3"))) musicAaTriangle(uint16_t *fb,float x0,float y0,float x1,float y1,float x2,float y2,uint16_t col){
 if(!fb)return;
 const int minX=max(0,(int)floorf(fminf(x0,fminf(x1,x2))-2.0f)),maxX=min(LCD_WIDTH-1,(int)ceilf(fmaxf(x0,fmaxf(x1,x2))+2.0f));
 const int minY=max(0,(int)floorf(fminf(y0,fminf(y1,y2))-2.0f)),maxY=min(LCD_HEIGHT-1,(int)ceilf(fmaxf(y0,fmaxf(y1,y2))+2.0f));
 for(int y=minY;y<=maxY;++y){
  uint16_t *row=fb+y*LCD_WIDTH;
  const float py=float(y)+0.5f;
  for(int x=minX;x<=maxX;++x){
   const float sd=musicTriSdf(float(x)+0.5f,py,x0,y0,x1,y1,x2,y2);
   if(sd<0.65f){
    const int a=sd<=-0.65f?255:int((0.65f-sd)*(255.0f/1.3f)+0.5f);
    row[x]=musicBlend565(row[x],col,a);
   }
  }
 }
}
static void __attribute__((optimize("O3"))) musicAaHeart(uint16_t *fb,float cx,float cy,uint16_t col){
 if(!fb)return;
 const int minX=max(0,(int)floorf(cx-16.0f)),maxX=min(LCD_WIDTH-1,(int)ceilf(cx+16.0f));
 const int minY=max(0,(int)floorf(cy-14.0f)),maxY=min(LCD_HEIGHT-1,(int)ceilf(cy+16.0f));
 const float lx=cx-5.8f,rx=cx+5.8f,ly=cy-3.6f,lr=6.7f;
 for(int y=minY;y<=maxY;++y){
  uint16_t *row=fb+y*LCD_WIDTH;
  const float py=float(y)+0.5f;
  for(int x=minX;x<=maxX;++x){
   const float px=float(x)+0.5f;
   const float dL=hypotf(px-lx,py-ly)-lr;
   const float dR=hypotf(px-rx,py-ly)-lr;
   const float dT=musicTriSdf(px,py,cx-11.8f,cy-0.8f,cx+11.8f,cy-0.8f,cx,cy+12.4f);
   const float sd=fminf(dT,fminf(dL,dR));
   if(sd<0.65f){
    const int a=sd<=-0.65f?255:int((0.65f-sd)*(255.0f/1.3f)+0.5f);
    row[x]=musicBlend565(row[x],col,a);
   }
  }
 }
}
void __attribute__((optimize("O3"))) drawMusicControl(int i){
 bool linked=bleConnected&&bleAuthed;
 if(!musicGlassScratch)musicGlassScratch=(uint16_t*)ps_malloc(FrostedControl::ScratchPixels*2);
  // Keep the central touch target active, but uncover the label while playing.
  if(i==3||(i==1&&musicPlaying))return;
  int x=musicControlX(i),y=musicControlY(i);uint16_t color=linked?C_WHITE:C_GREY;
  uint16_t *fb=gfx->getFramebuffer();
  int rad=(i==1)?MusicLayout::PlayRadius:MusicLayout::ControlRadius;
  FrostedControl::draw(fb,LCD_WIDTH,LCD_HEIGHT,x,y,musicPressed==i,musicGlassScratch,rad);
  if(i==1){
   musicAaTriangle(fb,float(x)-7.5f,float(y)-13.0f,float(x)-7.5f,float(y)+13.0f,float(x)+13.0f,float(y),color);
  }else {
   float sign=i==0?-1.0f:1.0f;
   musicAaTriangle(fb,float(x)-sign*11.5f,float(y)-14.0f,float(x)-sign*11.5f,float(y)+14.0f,float(x)+sign*9.5f,float(y),color);
   musicAaCapsule(fb,float(x)+sign*13.5f,float(y)-12.0f,float(x)+sign*13.5f,float(y)+12.0f,2.3f,color);
  }

}
void __attribute__((optimize("O3"))) drawMusicBottom(uint32_t second){
 bool linked=bleConnected&&bleAuthed;
 auto metadata=MusicLayout::metadata(imgs[5].showH,imgs[6].showH);
 if(linked&&(musicHave||imgs[5].showW)){drawTextImgSized(5,metadata.titleY,255,360,MusicLayout::TitleMaxHeight);drawTextImgSized(6,metadata.artistY,210,340,MusicLayout::ArtistMaxHeight);}
 else {printCentered(linked?"请在手机播放音乐":"手机未连接",CX,metadata.titleY,2,C_WHITE);}
 drawMusicTime(second);
 if(musicFavoriteNoticeUntil&&int32_t(musicFavoriteNoticeUntil-millis())>0){
  const char* notice=musicFavorite==1?"已收藏":musicFavorite==2?"已发送收藏":musicFavorite==3?"请在手机收藏":musicFavorite==4?"收藏未发送":"等待手机确认";
  printCentered(notice,CX,MusicLayout::NoticeY,1,C_WHITE);
 }

}
bool musicUiPatchSupported(const MusicScene::Key &key){
 return musicBackground&&musicBackgroundRevision==key.cover&&musicPartialSupported()&&!key.hud&&
   imgs[5].showW<=720&&imgs[5].showH<=80&&imgs[6].showW<=680&&imgs[6].showH<=60;
}
bool drawMusicUiPatch(const MusicScene::Key &key,unsigned pending){
 if(!pending||(pending&MusicScene::Full)||!musicUiPatchSupported(key)||!musicDisplayIdle())return false;
 // Title/status first; subsequent windows commit on later loop turns. The
 // display snapshot and full shownFrame stay coherent after every submission.
 unsigned patch=(pending&MusicScene::Bottom)?MusicScene::Bottom:
   (pending&MusicScene::Previous)?MusicScene::Previous:
   (pending&MusicScene::Next)?MusicScene::Next:0;
 if(!patch){MusicScene::commit(musicLastScene,key,pending&MusicScene::Favorite);return false;}
 auto r=patch==MusicScene::Bottom?VinylRefresh::Bottom:
   patch==MusicScene::Previous?VinylRefresh::Previous:VinylRefresh::Next;
 uint32_t start=micros(),second=musicSecond(millis());auto *fb=gfx->getFramebuffer();
 // Restore clean pixels, not the old button/letter pixels. This also keeps
 // frosted controls from accumulating blur, white edges or old heart colors.
 VinylRefresh::copy(fb,musicBackground,LCD_WIDTH,r);
 if(patch==MusicScene::Bottom)drawMusicBottom(second);
 else {
  drawMusicControl(patch==MusicScene::Previous?0:2);
 }
 if(!flushPartialNonBlocking(fb,r.x,r.y,r.w,r.h))return false;
 MusicScene::commit(musicLastScene,key,patch);
 if(patch==MusicScene::Bottom){musicDisplayedSecond=second;++musicBottomDraws;}
 else ++musicControlDraws;
 ++musicUiDraws;uint32_t us=musicRenderMeasured(start);if(us>musicUiMaxUs)musicUiMaxUs=us;
 return true;
}
void musicPrewarm(){
 if(!vinylMaterial){vinylMaterial=(uint16_t*)ps_malloc(MusicLayout::MaterialSide*MusicLayout::MaterialSide*2);if(vinylMaterial)VinylRender::discMaterial(vinylMaterial);}
 if(!musicBackground)musicBackground=(uint16_t*)ps_malloc(LCD_WIDTH*LCD_HEIGHT*2);
 if(musicBackground&&musicBackgroundRevision!=coverRevision){VinylRender::background(coverValid?coverBuf:nullptr,musicBackground,LCD_WIDTH,LCD_HEIGHT);musicBackgroundRevision=coverRevision;}
}
void __attribute__((optimize("O3"))) drawMusic(){
 uint32_t renderStart=micros();
 drawMusicBackground();onWaitScreen=false;frameIsMap=false;
 if(!vinylMaterial){vinylMaterial=(uint16_t*)ps_malloc(MusicLayout::MaterialSide*MusicLayout::MaterialSide*2);if(vinylMaterial)VinylRender::discMaterial(vinylMaterial);}
 VinylRender::disc(gfx->getFramebuffer(),LCD_WIDTH,LCD_HEIGHT,CX,MusicLayout::DiscY,coverValid?coverBuf:nullptr,vinylMaterial,vinylMotion.angle);
 // Park the tonearm outside while paused; during playback the stylus rests on
 // the outer groove area, never on top of the cover label.
 auto arm=VinylRender::tonearm(musicPlaying);
 uint16_t *fb=gfx->getFramebuffer();
 aaDisc(arm.pivotX,arm.pivotY,9.0f,0xCE79);aaDisc(arm.pivotX,arm.pivotY,4.0f,C_WHITE);
 musicAaCapsule(fb,float(arm.pivotX),float(arm.pivotY),float(arm.elbowX),float(arm.elbowY),2.3f,0xCE79);
 musicAaCapsule(fb,float(arm.elbowX),float(arm.elbowY),float(arm.tipX),float(arm.tipY),2.3f,0xCE79);
 float adx=float(arm.tipX-arm.elbowX),ady=float(arm.tipY-arm.elbowY),alen=fmaxf(1.0f,hypotf(adx,ady));
 float ux=adx/alen,uy=ady/alen;
 musicAaCapsule(fb,float(arm.tipX)-ux*12.5f,float(arm.tipY)-uy*12.5f,float(arm.tipX),float(arm.tipY),4.1f,C_WHITE);
 for(int i=0;i<3;++i)drawMusicControl(i);
 musicDisplayedSecond=musicSecond(millis());drawMusicBottom(musicDisplayedSecond);
 drawPageDots();drawPhoneVolume();
 needFlush=true;
 musicLastScene=musicSceneKey();musicSceneKnown=true;
 ++musicFullDraws;uint32_t us=musicRenderMeasured(renderStart);if(us>musicFullMaxUs)musicFullMaxUs=us;
}
void closeLyricsPage(){
 if(page!=11)return;androidLyrics.end();clearLyricsImage();pendingEvt="T,M,LY,0";
 page=2;touchEat=false;musicDirty=true;drawMusic();
}
void openLyricsPage(){
 if(page!=2||dragging||sliding||callOn||pairOn||buttonOverlayActive())return;
 page=11;androidLyrics.begin();clearLyricsImage();lyricsAskAt=millis();pageAt=millis();
 pendingEvt="T,M,LY,"+String(androidLyrics.request);musicDirty=true;onWaitScreen=false;
}
void drawLyricsPage(){
 musicSceneKnown=false;
 drawMusicBackground();onWaitScreen=false;frameIsMap=false;
 drawTextImgSized(5,56,255,300,34);
 drawTextImgSized(6,94,175,270,24);
 gfx->drawFastHLine(133,126,200,0x3186);
 bool linked=bleConnected&&bleAuthed;
 bool lyricsReady=linked&&imgs[12].showW&&imgs[12].showH<=180&&(androidLyrics.status==1||(hidMusicMode&&musicLyrics));
 if(lyricsReady){
  int scrollY=0;
  if(lyricsScrollAt){
   uint32_t dt=millis()-lyricsScrollAt;
   if(dt<LYRICS_SCROLL_MS){
    float t=1.0f-(float)dt/LYRICS_SCROLL_MS;
    scrollY=(int)lroundf(LYRICS_SCROLL_PX*t*t);
   }else{
    lyricsScrollAt=0;
   }
  }
  int baseY=148;
  if(imgs[12].showH<90)baseY=232-imgs[12].showH/2;
  drawTextImgClipped(12,baseY+scrollY,255,134,334);
 }else{
  lyricsScrollAt=0;
  const char *state=!linked?"手机未连接":(hidMusicMode&&!musicLyrics)?"请在手机开启逐句歌词":hidMusicMode?"正在匹配歌词":androidLyrics.status==2?"暂无匹配歌词":androidLyrics.status==3?"纯音乐 暂无歌词":androidLyrics.status==4?"歌词服务暂不可用":androidLyrics.status==5?"等待歌曲信息":androidLyrics.status==6?"暂无音乐播放":androidLyrics.status==7?"蓝牙传输暂不可用":androidLyrics.status==8?"间奏":"正在匹配歌词";
  printCentered(state,CX,222,1,C_GREY);
 }
 printCentered(musicPlaying?"播放中":"已暂停",CX,344,1,C_GREY);
 gfx->drawRoundRect(143,368,180,54,16,C_CYAN);printCentered("返回音乐",CX,387,2,C_WHITE);
 needFlush=true;
}
