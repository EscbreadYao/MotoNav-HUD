#pragma once
// 底部居中横向胶囊路口灯绘制（SDF 抗锯齿圆角与边框）。由 MotoNav.ino 按依赖顺序包含，仅编译一次。
static void drawAaPill(int x, int y, int w, int h, float r, uint16_t fillCol, uint8_t fillAlpha, uint16_t borderCol, float borderWidth) {
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb) {
    gfx->fillRoundRect(x, y, w, h, (int)r, fillCol);
    if (borderWidth > 0) gfx->drawRoundRect(x, y, w, h, (int)r, borderCol);
    return;
  }
  const float cx = x + (w - 1) * 0.5f;
  const float cy = y + (h - 1) * 0.5f;
  const float hx = w * 0.5f - r;
  const float hy = h * 0.5f - r;
  const int x0 = max(0, x - 1), x1 = min(LCD_WIDTH - 1, x + w);
  const int y0 = max(0, y - 1), y1 = min(LCD_HEIGHT - 1, y + h);
  for (int py = y0; py <= y1; ++py) {
    float dy = fabsf(py - cy) - hy;
    if (dy < 0.0f) dy = 0.0f;
    uint16_t *row = fb + py * LCD_WIDTH;
    for (int px = x0; px <= x1; ++px) {
      float dx = fabsf(px - cx) - hx;
      if (dx < 0.0f) dx = 0.0f;
      if (dx == 0.0f && dy == 0.0f) {
        row[px] = blend565(row[px], fillCol, fillAlpha);
        continue;
      }
      float d = (dx == 0.0f) ? (dy - r) : ((dy == 0.0f) ? (dx - r) : (sqrtf(dx * dx + dy * dy) - r));
      if (d >= 0.75f) continue;
      float outerCov = d <= -0.75f ? 1.0f : (0.75f - d) / 1.5f;
      uint8_t bgA = (uint8_t)(fillAlpha * outerCov + 0.5f);
      uint16_t dst = row[px];
      if (bgA > 0) dst = blend565(dst, fillCol, bgA);
      if (borderWidth > 0.0f && d > -borderWidth - 0.75f) {
        float innerCov = d <= -borderWidth + 0.75f ? (d - (-borderWidth - 0.75f)) / 1.5f : 1.0f;
        float edgeCov = fminf(outerCov, fmaxf(0.0f, fminf(1.0f, innerCov)));
        uint8_t brA = (uint8_t)(235.0f * edgeCov + 0.5f);
        if (brA > 0) dst = blend565(dst, borderCol, brA);
      }
      row[px] = dst;
    }
  }
}

void drawTrafficLightLab(uint32_t now) {
  const bool preview=trafficLightPreviewUntil && (int32_t)(trafficLightPreviewUntil-now)>0;
  const bool pending=!preview && trafficLightFrame.valid(now) && !trafficLightLab.valid(now);
  const bool other=!preview && trafficLightLab.phases[3].valid(now);
  const int cols=other?4:3,slotW=other?74:86,pad=8,h=54;
  const int w=cols*slotW+pad*2,x=CX-w/2,y=290;
  static int previousCols=0;
  if(previousCols>cols)navDirty=true;
  previousCols=cols;
  drawAaPill(x,y,w,h,h*0.5f,0x18E6,232,0x31A7,1.2f);
  uint32_t signature=preview?0xFFFF:0;
  bool prevKnown=false;
  for(int i=0;i<cols;++i) {
    const TrafficLightPhase &p=trafficLightLab.phases[i];
    const bool present=!preview&&p.valid(now);
    const bool known=present&&(p.status==1||p.status==4||p.status==-1);
    // Missing right-lamp data is a route cue only; do not create a phase/countdown.
    const bool rightMissing=!preview && !pending && i==2 && !known;
    const uint16_t pillBg=p.status==1?0x4882:p.status==4?0x0B23:0x49C0;
    const uint16_t pillBorder=p.status==1?0xF248:p.status==4?0x2E8C:0xFCA0;
    const uint16_t arrowCol=known?pillBorder:0x52AA;
    const int sx=x+pad+i*slotW,sy=y+6,sh=h-12,cy=sy+sh/2;
    if(i>0 && !known && !prevKnown) {
      gfx->drawFastVLine(sx,y+14,h-28,0x31A7);
    }
    if(known) {
      drawAaPill(sx+2,sy,slotW-4,sh,sh*0.5f,pillBg,245,pillBorder,1.5f);
    }
    const int ax=sx+(other?19:22);
    if(i==1) {
      gfx->fillRect(ax-2,cy-2,4,11,arrowCol);
      gfx->fillTriangle(ax,cy-10,ax-7,cy-1,ax+7,cy-1,arrowCol);
    } else if(i==0) {
      gfx->fillRect(ax+3,cy-4,4,13,arrowCol);
      gfx->fillRect(ax-4,cy-4,11,4,arrowCol);
      gfx->fillTriangle(ax-9,cy-2,ax-2,cy-9,ax-2,cy+5,arrowCol);
    } else if(i==2) {
      gfx->fillRect(ax-7,cy-4,4,13,arrowCol);
      gfx->fillRect(ax-7,cy-4,11,4,arrowCol);
      gfx->fillTriangle(ax+9,cy-2,ax+2,cy-9,ax+2,cy+5,arrowCol);
    } else {
      aaDisc(ax,cy,6.0f,arrowCol);
    }
    const int tx=sx+(other?48:56);
    unsigned seconds=present?p.seconds(now):0;
    if(rightMissing) {
      aaDisc(tx,cy,5.0f,0x52AA);
    } else if(known && seconds) {
      const int sz=seconds>=100?2:3;
      printCenteredXY(String(seconds),tx,cy,sz,C_WHITE);
    } else {
      printCenteredXY(String("--"),tx,cy,2,0x52AA);
    }
    prevKnown=known;
    signature=signature*31+(present?((p.status+2)*1000+seconds):0);
  }
  static uint32_t previous=0;
  if(signature!=previous) {
    Serial.printf("TL JUNCTION DRAW layout=bottom-pill preview=%d count=%u L=%u S=%u R=%u inNav=%d map=%d\n",preview,trafficLightLab.count(now),
      trafficLightLab.phases[0].seconds(now),trafficLightLab.phases[1].seconds(now),trafficLightLab.phases[2].seconds(now),inNav,mapModeActive());
    previous=signature;
  }
  needFlush=true;
}
