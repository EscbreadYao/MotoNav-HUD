#pragma once
#include "../../JunctionCard.h"
JunctionCard junctionCard;
static bool junctionVisible(){return junctionCard.ready && bleConnected && inNav && !cruiseOn && !navWaiting && navDir!="A" && junctionCard.visible(millis());}
static void junctionInit(){
  junctionCard.receiving=(uint8_t*)ps_malloc(JunctionCard::Capacity);
  junctionCard.shown=(uint8_t*)ps_malloc(JunctionCard::Capacity);
  if(!junctionCard.available()){
    free(junctionCard.receiving);free(junctionCard.shown);junctionCard.receiving=junctionCard.shown=nullptr;
  }
}
static inline int junctionTopY(bool hud3d=false){return hud3d?134:118;}
static inline int junctionBottomY(bool hud3d=false){return junctionTopY(hud3d)+(int)junctionCard.height+4;}
static void junctionDraw(bool hud3d=false){
  if(!junctionVisible())return;
  const int x=(LCD_WIDTH-junctionCard.width)/2,y=junctionTopY(hud3d);
  uint16_t *fb=gfx->getFramebuffer();if(!fb)return;
  gfx->fillRoundRect(x-4,y-4,junctionCard.width+8,junctionCard.height+8,5,C_BLACK);
  gfx->drawRoundRect(x-4,y-4,junctionCard.width+8,junctionCard.height+8,5,0x7bef);
  junctionCard.blit(fb+y*LCD_WIDTH+x,LCD_WIDTH);
}
