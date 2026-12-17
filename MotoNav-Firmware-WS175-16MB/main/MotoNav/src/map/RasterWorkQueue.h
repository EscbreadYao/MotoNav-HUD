#pragma once
#include "../../RasterWork.h"

RasterWork pendingRasterWork;
int pendingRasterId=-1,pendingRasterTheme=-1;
uint32_t pendingRasterEpoch=0;
uint32_t pendingRasterSinceMs=0;
bool pendingRasterKeep=false,pendingRasterCarry=false;
uint32_t rasterWorkMaxUs = 0;

void cancelPendingRaster() {
  if(pendingRasterWork.active) {
    Bulk &b=bulks[3];
    if(b.id==pendingRasterId){b.done=false;b.got=0;memset(b.mask,0,sizeof(b.mask));}
  }
  rasterWorkCancel(pendingRasterWork);
}
namespace CoastVector { void releaseWorkspace(); }
bool queueRasterWork(const uint8_t *p,uint32_t len,int id) {
  if (CoastVectorTile::magic(p, len)) return CoastVectorTile::accept(p, len);
  RasterHeader next;
  if(!rasterCheck(p,len,next,RASTER_MAX_PX,RASTER_BUF_BYTES))return false;
  if(next.dataEnd!=len)return parseRaster(p,len); // Existing optional geometry extension.
  if(!rasterWorkBuf) {
    CoastVectorTile::release();
    CoastVector::releaseWorkspace();
    rasterWorkBuf=(uint8_t *)ps_malloc(RASTER_BUF_BYTES);
    while(!rasterWorkBuf && rasterHistCap > 0) {
      int hi = --rasterHistCap;
      if (rasterHistBuf[hi]) { free(rasterHistBuf[hi]); rasterHistBuf[hi] = nullptr; }
      rasterHistValid[hi] = false;
      rasterWorkBuf = (uint8_t *)ps_malloc(RASTER_BUF_BYTES);
    }
  }
  if(!rasterWorkBuf)return false; // Preserve both published maps if staging allocation fails.
  RasterHeader old=currentRasterHeader();
  pendingRasterKeep=canKeepRaster(old,next);
  pendingRasterId=id;pendingRasterTheme=themeIdx;
  pendingRasterEpoch=mediaConnectionEpoch;pendingRasterCarry=rasterBuildingCarryOn;
  pendingRasterSinceMs=millis();
  // Front AND previous-map fallback remain immutable until the whole new map is ready.
  rasterWorkBegin(pendingRasterWork,p,next,rasterWorkBuf,rasterBuf,old,
                  pendingRasterKeep && rasterBuildingCarryOn && (themeIdx==1 || themeIdx==ST_GTA6 || themeIdx==ST_GTA6_2D));
  return true;
}
bool holdMapFrameForRaster(uint32_t now) {
  // Keep the current frame on the panel while completing the next raster.
  // In exceptional slow cases allow normal redraws after the short hold.
  constexpr uint32_t maxHoldMs = 350;
  return pendingRasterWork.active && now - pendingRasterSinceMs < maxHoldMs;
}
void pollRasterWork(uint32_t budgetUs) {
  if(!pendingRasterWork.active)return;
  Bulk &b=bulks[3];
  if(!bleConnected || !bleAuthed || pendingRasterEpoch!=mediaConnectionEpoch ||
     b.id!=pendingRasterId || b.buf!=pendingRasterWork.packet ||
     pendingRasterTheme!=themeIdx || pendingRasterCarry!=rasterBuildingCarryOn) {
    cancelPendingRaster();return;
  }
  const uint32_t started=micros();
  do {
    if(rasterWorkStep(pendingRasterWork)) {
      if(!pendingRasterKeep) clearRasterHistory();
      else pushRasterBackToHistory(pendingRasterWork.next);
      uint8_t *previousBack=rasterBackBuf;
      rasterBackBuf=rasterWorkBuf;
      rasterWorkBuf=previousBack;
      installDecodedRaster(pendingRasterWork.packet,pendingRasterWork.next,pendingRasterWork.old,pendingRasterKeep);
      b.done=true;queueAck("K,3,"+String(pendingRasterId));navDirty=true;
#if FPS_SERIAL_DIAGNOSTICS
      Serial.printf("MAPINSTALL id=%d bytes=%u ms=%u roofs=%u\n",pendingRasterId,
                    (unsigned)b.total,(unsigned)(millis()-pendingRasterSinceMs),
                    (unsigned)pendingRasterWork.next.buildings);
#endif
      rasterWorkCancel(pendingRasterWork);
      break;
    }
  } while((uint32_t)(micros()-started)<budgetUs);
  const uint32_t elapsed = micros() - started;
  if (elapsed > rasterWorkMaxUs) rasterWorkMaxUs = elapsed;
}
