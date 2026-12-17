#pragma once
#include "AtlasFineTile.h"
// Atlas packets are material indices, independent of camera angle and day/night.
namespace AtlasMap {
static constexpr int Width=466, Top=126, Bottom=NavigationLayoutA::MapBottom;
static constexpr int Roof=11;
static const uint32_t day[16]={
  0x0b1c1b,0x7a8d86,0x8a9a94,0x527d66,0x436d57,0x2b7991,0x4590a1,0xaab8b0,
  0xbfc9c2,0xd8ddd2,0x5e706e,0x96a69f,0x506566,0x648073,0x356c,0xa71a
};
static const uint32_t dark[16]={
  0x060c0f,0x24383d,0x2d4349,0x25463b,0x1d3b31,0x14384a,0x1e5061,0x4a5f64,
  0x637b80,0x93a6a8,0x1c2d33,0x42545b,0x1a2b32,0x294a42,0x356c,0xa71a
};
static uint16_t colors[Bottom-Top+1][16], *framebuffer;
static IcePerspective::View view;
static IcePerspective::Raster source;
static const AtlasFine::Tile *fineTile=nullptr;
static uint16_t fineColors[25][256];
static bool fineNight=false,fineTilt=false,fineFull=false;
static const uint16_t *fineKey=nullptr;
static unsigned fineRevision=0;
static int fineLevel256(int y){
  if(fineFull)return 0;
  // Smooth bezel-matched vignette (#0b1c1b) with 8-bit precision for Bayer dithering (zero color banding)
  const int topStart=fineTilt?36:44, topEnd=fineTilt?218:220;
  const int tTop=max(0,min(255,(topEnd-y)*255/(topEnd-topStart)));
  const int sTop=min(255,(tTop*tTop)/255+(tTop*36)/255);
  const int tBot=max(0,min(255,(y-302)*255/116));
  const int sBot=((tBot*tBot*(765-2*tBot))/65025)*244/255;
  return max(sTop,sBot);
}
static int fineLevel(int y){
  return (fineLevel256(y)*24+127)/255;
}
static void prepareFine(const AtlasFine::Tile &tile,bool night,bool tilt,bool full=false){
  if(!tile.tiled)AtlasFine::prepareTiled(const_cast<AtlasFine::Tile&>(tile));
  const auto *key=tile.palette[night];
  // Rebuild when a new tile arrives, even if it reuses the same storage.
  if(fineKey==key&&fineRevision==tile.revision&&fineNight==night&&fineTilt==tilt&&fineFull==full)return;
  fineKey=key;fineRevision=tile.revision;fineNight=night;fineTilt=tilt;fineFull=full;
  for(int i=0;i<256;i++){
    fineColors[0][i]=key[i];
    if(!full)for(int level=1;level<=24;level++)fineColors[level][i]=blend565(key[i],key[0],level*255/24);
  }
}
static bool atlasNight, prepared=false, cachedNight, cachedTilt, cachedFull;
static uint8_t shade(int y,bool tilt){
  const int end=tilt?218:177, start=tilt?131:105;
  const int t=max(0,min(255,(end-y)*255/(end-start)));
  const int lower=max(0,(y-303)*173/(Bottom-303));
  return max((t*t*(765-2*t))/65025,lower);
}
static void prepare(bool night,bool tilted,bool full=false){
  if(prepared&&cachedNight==night&&cachedTilt==tilted&&cachedFull==full)return;
  prepared=true;cachedNight=night;cachedTilt=tilted;cachedFull=full;
  const auto *p=night?dark:day;
  for(int y=Top;y<=(full?Top:Bottom);y++){
    auto &row=colors[y-Top];
    const auto fill=Classic::color(p[0]);
    const int opacity=full?0:shade(y,tilted);
    for(int i=0;i<14;i++)row[i]=blend565(Classic::color(p[i]),fill,opacity);
    row[14]=row[15]=fill;
    if(full){
      row[1]=row[2]=row[10]=Classic::color(night?0x435653:0x81958b);
      row[3]=row[4]=row[13]=Classic::color(night?0x325b4d:0x6c997e);
      row[5]=Classic::color(night?0x174555:0x238eaa);
      row[6]=Classic::color(night?0x256677:0x51a8b6);
      row[8]=Classic::color(night?0x829b96:0xb7c8bf);
      row[9]=Classic::color(night?0xa9c0b8:0xd9e1d5);
      // In C these indices preserve source-pixel coverage for strokes that
      // occupy only part of a 2 m texel. A/B retain their original palettes.
      row[2]=blend565(row[1],row[8],85);
      row[10]=blend565(row[1],row[8],170);
      row[11]=blend565(row[3],row[8],85);
      row[12]=blend565(row[3],row[8],170);
      row[14]=blend565(row[5],row[6],128);
      row[15]=blend565(row[6],row[7],128);
    }
  }
}
// Keep the older packed format out of the hot full-circle sampler.
static void __attribute__((noinline,optimize("Oz"))) legacyRow(
    int left,int right,int32_t u,int32_t v,int32_t du,int32_t dv,
    uint16_t *row,const uint16_t *palette){
  for(int x=left;x<=right;x++,u+=du,v+=dv)
    row[x]=IceMap::packedSample(u,v,palette,source.bytes,source.width,source.height,
                                source.blocksWide,source.roadTiles,source.tileCount);
}
static void __attribute__((optimize("O3"))) rows(int begin,int end,int step){
  static const uint8_t bayer4[4]={0,8,2,10};
  const bool full=view.mapTop==0;
  for(int y=begin;y<end;y+=step){
    const int op256=fineTile?fineLevel256(y):0;
    const int lvl=fineTile?min(24,(op256*24+bayer4[y&3]*16)/255):0;
    const auto *palette=fineTile?fineColors[lvl]:colors[full?0:y-Top];
    auto *row=framebuffer+y*Width;
    if(fineTile&&lvl>=24){
      IcePerspective::backgroundSpan(row,0,Width,palette[0]);continue;
    }
    const int left=IcePerspective::discLeft[y],right=IcePerspective::discRight[y];
    float wx,wy,rightStep;
    if(!view.row(y,left,wx,wy,rightStep)){
      IcePerspective::backgroundSpan(row,0,Width,palette[0]);continue;
    }
    IcePerspective::backgroundSpan(row,0,left,palette[0]);
    IcePerspective::backgroundSpan(row,right+1,Width,palette[0]);
    const float fixed=65536.f/(fineTile?AtlasFine::Mpp*fineTile->scale():source.mpp);
    int32_t u=lroundf((wx-(fineTile?fineTile->x:source.x0))*fixed);
    int32_t v=lroundf(((fineTile?fineTile->y:source.y0)-wy)*fixed);
    const int32_t du=lroundf(rightStep*view.cs*fixed),dv=lroundf(rightStep*view.sn*fixed);
    if(fineTile){
      const uint16_t edgeFill=fineFull?palette[0]:palette[1];
      if(fineTile->tiled&&fineTile->haloPtr){
        const AtlasFine::RowArgs ra{fineTile->haloPtr,fineTile->quadUniformBit,palette,row,left,right,u,v,du,dv,edgeFill};
        AtlasFine::renderHaloRow(&ra);
      }else for(int x=left;x<=right;x++,u+=du,v+=dv)
        row[x]=AtlasFine::sample(*fineTile,u,v,palette,edgeFill);
    }else legacyRow(left,right,u,v,du,dv,row,palette);
  }
}
static void __attribute__((optimize("O3"))) roofFaces(){
  const auto wall=Classic::color(atlasNight?0x1a2c33:0x546765);
  // Read lower rows before writing them. The lift is bounded in screen pixels
  // and is a visual depth cue, independent of unprovided real building heights.
  for(int y=170;y<=Bottom-7;y++){
    const int lift=y<230?2:y<285?4:6;
    const auto *upper=framebuffer+(y+lift)*Width+1;
    const auto *side=framebuffer+(y+lift-1)*Width+2;
    auto *row=framebuffer+y*Width;
    const int lvl=fineTile?fineLevel(y):0;
    const auto paint=fineTile?fineColors[lvl][Roof]:colors[y-Top][Roof];
    const auto sourceRoof=fineTile?fineColors[fineLevel(y+lift)][Roof]:colors[y+lift-Top][Roof];
    const auto sideRoof=fineTile?fineColors[fineLevel(y+lift-1)][Roof]:colors[y+lift-1-Top][Roof];
    const int x0=max<int>(IcePerspective::discLeft[y],IcePerspective::discLeft[y+lift]+2);
    const int x1=min<int>(IcePerspective::discRight[y],IcePerspective::discRight[y+lift]-2);
    const uint32_t wallAlpha=uint32_t((fineTile?(255-lvl*255/24):(255-shade(y,true)))*2/3);
    for(int x=x0;x<=x1;x++){
      if(upper[x]==sourceRoof)row[x]=paint;
      else if(side[x]==sideRoof)row[x]=blend565(row[x],wall,wallAlpha);
    }
  }
}
}
static void __attribute__((noinline,optimize("Oz"))) drawAtlasMapFrame(float cx,float cy,float sc,float cs,float sn,unsigned long start){
  using namespace AtlasMap;
  const bool tilt=styleIdx()==ST_ATLAS_TILT;
  const bool full=styleIdx()==ST_ATLAS_FULL;
  const bool flat=styleIdx()==ST_ATLAS_FLAT;
  const auto &current=AtlasFine::tile;
  const bool overview=flat&&current.frame==posFrame&&current.overview&&start-current.receivedAt<4300&&
                      routeN>1&&routeFrame==posFrame&&navDist>=150;
  fineTile=AtlasFine::compatible(current,posFrame,full)&&(!current.overview||overview)?&current:nullptr;
  atlasNight=nightOn;
  auto p=IceMap::palette(true);p.background=Classic::color(nightOn?dark[0]:day[0]);
  p.accent=Classic::color(0x88E0F3);p.ink=Classic::color(0xF6FAF4);
  p.muted=Classic::color(0xB9CECF);p.road=Classic::color(nightOn?dark[8]:day[8]);
  view={};view.cx=cx;view.cy=cy;view.cs=cs;view.sn=sn;view.tilted=tilt;
  // M3.2: Wider coastal FOV + 1:1 native texel sharpness (eliminates 1.94x upscale jaggies)
  // and high-horizon full-disc 2.5D tilt for Coast B (eliminates top/edge black cutoff).
  if(fineTile&&!full){
    view.nearScale=tilt?fmaxf(.62f,fminf(.84f,sc*1.32f)):fmaxf(.52f,fminf(.72f,sc*1.15f));
    if(tilt)view.horizonY=-10.f;
  }else{
    view.nearScale=fmaxf(.74f,fminf(1.14f,sc*1.9f));
  }
  view.playerY=NavigationLayoutA::PlayerY;view.mapBottom=Bottom;
  if(full||fineTile){view.mapTop=0;view.mapBottom=Width-1;}
  if(overview&&fineTile){
    const float half=1200.f*current.scale();
    const float t=fmaxf(0.f,fminf(1.f,(float(start-current.receivedAt)-1300.f)/1050.f));
    const float ease=t*t*(3.f-2.f*t);
    int32_t x0=rbBox[0],x1=rbBox[2],y0=rbBox[1],y1=rbBox[3];
    for(int b=1;b*RB_STEP<routeN-1;b++){
      x0=min(x0,rbBox[b*4]);y0=min(y0,rbBox[b*4+1]);
      x1=max(x1,rbBox[b*4+2]);y1=max(y1,rbBox[b*4+3]);
    }
    const float centerX=(x0+x1)*.5f,centerY=(y0+y1)*.5f;
    const float radius=fmaxf(90.f,hypotf(x1-x0,y1-y0)*.5f);
    view.cx=centerX+(cx-centerX)*ease*.35f;
    view.cy=centerY+(cy-centerY)*ease*.35f;
    view.cs=1;view.sn=0;view.playerY=230+32*ease;
    view.nearScale=fmaxf(232.f/half,194.f/radius)*(1+.37f*ease);
  }
  IcePerspective::prepareDisc();
  framebuffer=gfx->getFramebuffer();
  const bool liveVec=!full&&!overview&&framebuffer&&CoastVectorTile::compatible(posFrame)&&
                     fabsf(cx-float(CoastVectorTile::tile.centerX))<1080.f&&
                     fabsf(cy-float(CoastVectorTile::tile.centerY))<1080.f;
  const bool raster=framebuffer&&rasterValid&&rasterFrame==posFrame&&rasHasPal&&
                    rasPal[15]==(full?0xA71C:0xA71A)&&rasPal[14]==0x356C&&rasterBuf;
  const bool vector=mapValid&&mapFrame==posFrame;
  if(liveVec){
    if(!cruiseOn&&routeN>1&&routeFrame==posFrame)updateRouteProgress(cx,cy);
    const float split=fmaxf(0.f,routeProg);
    // VTX6.4 Scenic Coast Atlas aerial perspective (+16% closer zoom for bold roads & 3D buildings!)
    const float vScale=tilt?fmaxf(.62f,fminf(.84f,sc*1.46f)):fmaxf(.56f,fminf(.76f,sc*1.32f));
    CoastVector::renderLiveTile(
        CoastVectorTile::tile,cx,cy,cs,sn,tilt,nightOn,vScale,
        !cruiseOn&&routeN>1&&routeFrame==posFrame,
        split>0.f&&trailMode==1,
        routeN,split,routeX,routeY);
    if(!cruiseOn&&!cleanOn&&routeFrame==posFrame&&lightN>0)
      CoastVector::drawRouteTrafficLights(lightN,routeProg,lightX,lightY,lightU);
    p.background=CoastVector::makePalette(nightOn).hud;
    profMark(0);profMark(1);
  }else if(fineTile&&framebuffer){
    prepareFine(*fineTile,nightOn,tilt,full);
    p.background=fineColors[0][0];
    parallelRows(rows,0,Width);
    // Avoid 3-step horizontal fault lines (y=230/285) on fineTile; keep clean flat roofs on fallback.
  }else if(raster){
    if(!full){
      IcePerspective::backgroundSpan(framebuffer,0,Top*Width,p.background);
      IcePerspective::backgroundSpan(framebuffer,(Bottom+1)*Width,Width*Width,p.background);
    }
    prepare(nightOn,tilt,full);prepareIceUniformTiles();
    source={rasterBuf,iceUniformTiles,rasW,rasH,rasBW,iceUniformCount,float(rasX0),float(rasY0),rasMpp};
    parallelRows(rows,full?0:Top,view.mapBottom+1);
    if(tilt)roofFaces();
  }else{
    gfx->fillScreen(p.background);
    if(vector)iceMapVectorRoads(view,p.road);
  }
  if(!liveVec){
  profMark(0);profMark(1);
  if(!cruiseOn&&routeN>1&&routeFrame==posFrame){
    if(!overview)updateRouteProgress(cx,cy);
    const float split=overview?0:fmaxf(0,routeProg);
    auto routeView=view;
    if(!full&&!overview&&fineTile){
      routeView.mapTop=tilt?156:IcePerspective::MapTop;
      routeView.mapBottom=366;
      routeView.fadeForward=true;
      routeView.background=p.background;
    }
    if(split>0&&trailMode==1)iceProjectedRoute(0,split,routeView,p.passed,255,0,0,0,full?.65f:.45f);
    const auto outline=Classic::color(full?0x343b30:nightOn?0x162022:0x1b2826);
    const auto yellow=Classic::color(nightOn?0xF8BD58:0xFFD06A);
    const float width=full?.70f:overview?.42f:.52f;
    iceProjectedRoute(split,float(routeN-1),routeView,outline,255,full?3.1f:2.2f,0,0,width);
    iceProjectedRoute(split,float(routeN-1),routeView,yellow,255,0,0,0,width);
    if(overview&&fineTile){
      float wx,wy,x,y;
      for(int endpoint : {0,routeN-1}){
        routePt(endpoint,wx,wy);
        if(view.world(wx,wy,x,y)){
          Classic::disc(x,y,5.5f,outline);
          Classic::disc(x,y,3.5f,endpoint?yellow:p.accent);
        }
      }
    }
  }
  }
  const auto geometryDone=millis();profMark(2);mapMsAcc+=geometryDone-start;
  const auto hud=iceMapLiveHud(start,cs,sn);
  const uint16_t rim=Classic::color(0x1b2523);
  const uint16_t guideRim=full&&fineTile&&!nightOn?rim:0;
  if(overview&&fineTile){
    IceMap::fadeFooter(hud,p,guideRim);
  }else{
    const bool floatHud=full||fineTile||liveVec;
    IceMap::drawHud(hud,nightOn,true,&p,floatHud,guideRim);
    const uint16_t roadRim=guideRim?guideRim:(floatHud&&!nightOn?Classic::color(0x071619):0);
    if(floatHud&&!guideRim){
      v13mFocusRoad(NavigationLayoutA::RoadTop+2,Classic::color(0x040d10),NavigationLayoutA::RoadWidth,
                    NavigationLayoutA::RoadInkHeight,Classic::color(0x040d10),false);
    }
    v13mFocusRoad(NavigationLayoutA::RoadTop,Classic::color(0xFFFFFF),NavigationLayoutA::RoadWidth,
                  NavigationLayoutA::RoadInkHeight,roadRim,floatHud&&!roadRim);
    if(!liveVec&&!fineTile&&!raster&&!vector)Classic::centered(Classic::Tiny12,"WAITING FOR MAP",233,253,p.muted);
  }
  drawNavHints(30);
  profMark(9);ovlMsAcc+=millis()-geometryDone;mapDrawMsAcc+=millis()-start;mapFrames++;needFlush=true;
}
