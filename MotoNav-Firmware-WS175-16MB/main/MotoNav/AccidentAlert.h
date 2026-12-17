#pragma once
static bool accidentVisible=false;
static int accidentDistance=0;
static uint32_t accidentAt=0,accidentEpoch=0;
static void clearAccident(){accidentVisible=false;}
static bool accidentCommand(const String &m){
  if(!m.startsWith("#ACC"))return false;
  clearAccident();
  int distance=0,used=0;
  if(bleAuthed && inNav && sscanf(m.c_str(),"#ACC,%d%n",&distance,&used)==1 && used==(int)m.length() && distance>=0 && distance<=1500){
    accidentVisible=true;accidentDistance=distance;accidentAt=millis();accidentEpoch=mediaConnectionEpoch;
  }
  navDirty=true;return true;
}
static bool accidentIsVisible(){
  if(accidentVisible && (!bleConnected || !inNav || accidentEpoch!=mediaConnectionEpoch || millis()-accidentAt>8000))clearAccident();
  return accidentVisible;
}
static void drawAccidentIcon(int cx,int y){
  const uint16_t yellow=0xFFE0;
  // Two cars facing an impact burst. Windscreens and wheels remain legible at 1.75 inches.
  gfx->fillRoundRect(cx-36,y+13,31,13,3,yellow);
  gfx->fillTriangle(cx-32,y+13,cx-27,y+4,cx-13,y+13,yellow);
  gfx->fillTriangle(cx-27,y+4,cx-16,y+4,cx-13,y+13,yellow);
  gfx->fillTriangle(cx-26,y+7,cx-18,y+7,cx-16,y+13,C_BLACK);
  gfx->fillRoundRect(cx+5,y+13,31,13,3,yellow);
  gfx->fillTriangle(cx+13,y+13,cx+16,y+4,cx+32,y+13,yellow);
  gfx->fillTriangle(cx+16,y+4,cx+27,y+4,cx+32,y+13,yellow);
  gfx->fillTriangle(cx+18,y+7,cx+26,y+7,cx+16,y+13,C_BLACK);
  for(int dx=-29;dx<=29;dx+=58){
    gfx->fillCircle(cx+dx,y+26,4,yellow);
    gfx->fillCircle(cx+(dx<0?-12:12),y+26,4,yellow);
  }
  static const int rays[][2]={{0,-8},{0,8},{-8,0},{8,0},{-6,-6},{6,-6},{-6,6},{6,6}};
  for(auto &ray:rays)gfx->drawLine(cx,y+8,cx+ray[0],y+8+ray[1],yellow);
  gfx->fillCircle(cx,y+8,2,0xFD20);
}
static void drawAccident(){
  if(!accidentIsVisible())return;
  const int x=52,y=262,w=120,h=72;
  const uint16_t yellow=0xFFE0;
  gfx->fillRoundRect(x,y,w,h,10,C_BLACK);
  drawAccidentIcon(x+w/2,y+6);
  printOutlined(String(accidentDistance)+"m",x+w/2,y+41,3,yellow);
}
