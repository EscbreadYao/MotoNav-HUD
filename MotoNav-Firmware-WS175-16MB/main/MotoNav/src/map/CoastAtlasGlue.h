#pragma once
// Coast Atlas B · 2.5D (ST_ATLAS_TILT = 21) lean VTX1 integration (zero AtlasFine/iceUniformTiles DRAM bloat).
namespace AtlasFine {
static inline uint32_t spread565(uint16_t c) {
  return ((uint32_t)c | ((uint32_t)c << 16)) & 0x07E0F81Fu;
}
}
#include "IcePerspective.h"
namespace IcePerspective {
static inline void backgroundSpan(uint16_t *dst, int from, int to, uint16_t color) {
  for (int x = from; x < to; ++x) dst[x] = color;
}
}
#include "IceMapHud.h"
#include "CoastVectorEngine.h"

static const TrafficLightPhase *coastHudPhase(const char *dir, uint32_t now) {
  int idx = 1;
  if (dir && (strcmp(dir, "L") == 0 || strcmp(dir, "SL") == 0 || strcmp(dir, "U") == 0)) idx = 0;
  else if (dir && (strcmp(dir, "R") == 0 || strcmp(dir, "SR") == 0)) idx = 2;
  if (trafficLightLab.phases[idx].valid(now)) return &trafficLightLab.phases[idx];
  for (int i = 0; i < 4; i++) if (trafficLightLab.phases[i].valid(now)) return &trafficLightLab.phases[i];
  return nullptr;
}

static int focusDirection() {
  return navDir == "L" ? 0 : navDir == "S" ? 1 : navDir == "R" ? 2
       : navDir == "U" ? 3 : navDir == "SL" ? 4 : navDir == "SR" ? 5 : -1;
}

static IceMap::Hud iceMapLiveHud(unsigned long now, float cs = 1, float sn = 0) {
  IceMap::Hud h;
  h.guidance = !cruiseOn && navDist >= 0;
  h.distance = navDist;
  h.direction = focusDirection();
  h.speed = speedKmh;
  h.trip = tripOn && !cleanOn;
  h.eta = tripEta;
  h.remaining = tripRemainM;
  h.lights = tripLights;
  h.speedLimit = !cleanOn && hasCam && camLimit > 0 ? camLimit : -1;
  h.progress = progOn && tripOn ? tripFrac() : -1;
  HomeClock::Reading clock;
  if (homeClock.read(now, clock)) {
    h.minuteOfDay = clock.hour * 60 + clock.minute;
    if (h.trip && IceMap::validEta(h.eta)) {
      const int minutes = (h.eta / 100 * 60 + h.eta % 100 - h.minuteOfDay + 1440) % 1440;
      if (minutes <= 599) h.minutesLeft = minutes;
    }
  }
  const bool locationFresh = posAt && now - posAt <= 2500 && !gpsWeak;
  if (!cleanOn && !cruiseOn) {
    h.laneCount = max(0, min(8, laneN));
    for (int i = 0; i < h.laneCount; i++) {
      h.laneAllowed[i] = laneBg[i] <= 12 ? laneFlags(laneBg[i]) : 0;
      h.laneRecommended[i] = laneFr[i] <= 12 ? laneFlags(laneFr[i]) : 0;
    }
    if (h.guidance) {
      if (const auto *phase = coastHudPhase(navDir.c_str(), now)) {
        h.phaseSeconds = phase->seconds(now);
        h.phaseStatus = phase->status;
        h.waitAtSignal = locationFresh && navStoppedAt && now - navStoppedAt >= 2000 &&
                         posKmh == 0 && h.speed <= 1 && !rerouteAt && h.distance <= 180;
      }
      h.showNorth = locationFresh;
      h.northX = -sn;
      h.northY = -cs;
    }
  }
  static unsigned long reminderAt = 0;
  if (pmuOK && !usbIn && batPct >= 0 && batPct <= 20) {
    h.battery = batPct;
    if (batPct >= 10) reminderAt = 0;
    else if (!h.showNorth && !h.phaseSeconds && !rerouteAt && !fasterAt && !gpsWeak &&
             (!h.guidance || h.distance > 350)) {
      if (!reminderAt || now - reminderAt >= 10UL * 60 * 1000) reminderAt = now;
      h.batteryPulse = now - reminderAt < 1500;
    }
  } else reminderAt = 0;
  return h;
}

static void __attribute__((noinline, optimize("Oz"))) drawCoastAtlasTiltFrame(
    float cx, float cy, float sc, float cs, float sn, unsigned long start) {
  auto p = IceMap::palette(true);
  p.background = CoastVector::makePalette(nightOn).hud;
  p.accent = Classic::color(0x88E0F3);
  p.ink = Classic::color(0xF6FAF4);
  p.muted = Classic::color(0xB9CECF);

  IcePerspective::prepareDisc();
  uint16_t *framebuffer = gfx->getFramebuffer();
  const bool liveVec = framebuffer && CoastVectorTile::compatible(posFrame) &&
                       fabsf(cx - float(CoastVectorTile::tile.centerX)) < 1080.0f &&
                       fabsf(cy - float(CoastVectorTile::tile.centerY)) < 1080.0f;

  if (liveVec) {
    if (!cruiseOn && routeN > 1 && routeFrame == posFrame) updateRouteProgress(cx, cy);
    const float split = fmaxf(0.0f, routeProg);
    const float vScale = fmaxf(0.62f, fminf(1.21f, sc * 1.32f));
    CoastVector::renderLiveTile(
        CoastVectorTile::tile, cx, cy, cs, sn, true /* tilted 2.5D */, nightOn, vScale,
        !cruiseOn && routeN > 1 && routeFrame == posFrame,
        split > 0.0f && trailMode == 1,
        routeN, split, routeX, routeY);
    if (!cruiseOn && !cleanOn && routeFrame == posFrame && lightN > 0)
      CoastVector::drawRouteTrafficLights(lightN, routeProg, lightX, lightY, lightU);
  } else {
    gfx->fillScreen(p.background);
  }
  profMark(0); profMark(1);
  const auto geometryDone = millis(); profMark(2); mapMsAcc += geometryDone - start;

  const auto hud = iceMapLiveHud(start, cs, sn);
  IceMap::drawHud(hud, nightOn, true, &p, liveVec, 0);
  if (imgs[0].showW > 0 && imgs[0].showH > 0) {
    drawTextImgSized(0, NavigationLayoutA::RoadTop, 0, NavigationLayoutA::RoadWidth, NavigationLayoutA::RoadInkHeight);
  }
  if (!liveVec) {
    Classic::centered(Classic::Tiny12, "WAITING FOR MAP", 233, 253, p.muted);
  }
  drawNavHints(30);
  profMark(9);
  ovlMsAcc += millis() - geometryDone;
  mapDrawMsAcc += millis() - start;
  mapFrames++;
  needFlush = true;
}
