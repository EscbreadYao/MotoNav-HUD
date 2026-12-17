#pragma once
// 纯 HUD 固件跨模块前置声明。只保留当前编译链实际需要的符号。
void saveAndRestart(const char *key, int val, bool isBool);
void setScreenDeg(int d, bool save);
void initRotSpan();
void saveRotIfDue();
void flushWait();
void flushAsync();
void flushSync();
void initDoubleBuffer();

int16_t rnd(float v);
void addPrim(const struct Prim &p);
float primAlpha(const struct Prim &p, float px, float py);
void iconBegin();
void iconRender();
void iconFitAt(float cx, float top, float bottom, float maxW);
void iconFit(float top, float bottom, float maxW);
void iconEnd();
void iconCircle(float x, float y, float r, uint16_t c);
void thickLine(float x0, float y0, float x1, float y1, float w, uint16_t c);
void arrowHead(float x, float y, float deg, float s, uint16_t c);
float min4(float a, float b, float c, float d);
float max4(float a, float b, float c, float d);
void printCentered(const char *s, int x, int y, int size, uint16_t color);
void printCentered(const String &s, int x, int y, int size, uint16_t color);
void printCenteredXY(const char *s, int cx, int cy, int size, uint16_t color);
void printCenteredXY(const String &s, int cx, int cy, int size, uint16_t color);
int formatDist(int m, char *buf, size_t cap);
String distText(int m);
void bentStroke(float ox, float oy, float stem, float arm, float deg, float fillet, float w, uint16_t stemCol, uint16_t armCol, float &endX, float &endY, float maxT);
void drawTurn(float deg, uint16_t col, float cy, float k);
void drawUturn(uint16_t col, float cy, float k);
void drawArrive(uint16_t col, float cy, float k);
bool dirAngle(const String &dir, float &deg);
void drawBigIconAt(const String &dir, uint16_t col, float cy, float laneK, float cx, float top, float bottom, float maxW);
void drawBigIcon(const String &dir, uint16_t col, float cy, float laneK, float top, float bottom);
void drawPreviewTurn(float deg, float cy, float k);
void drawPreviewUturn(float cy, float k);
void drawPreviewArrive(float cy, float k);
void drawPreview(const String &dir, float cy, float k, float top, float bottom);

void buildRingLut();
void aaDisc(float cx, float cy, float rad, uint16_t c);
void fillAnnulus(float rIn, float rOut, uint16_t c);
void fillRingBand(float p0, float p1, float rIn, float rOut, uint16_t c);
void drawRingTrack();
void drawRingProgress(float p, int thick, uint16_t col);
float tripFrac();
void drawTripDot(float p);
void drawTripRing(float p);
void drawRedRing();

void batInit();
void batPoll();
void drawBattery(int x0, int y0, bool outlined);
void drawStatus();
void drawSpeedBlock(bool over);
uint8_t laneFlags(uint8_t code);
void arcLine(float ox, float oy, float r, float a0, float a1, float w, uint16_t col);
void drawLaneGlyph(float cx, float y0, float h, uint8_t flags, uint16_t col);
void drawLanes(int y0);
void drawLanesAt(float centerX, float y0, float maxW, float h);

void drawTextImg(int slot, int y0, uint8_t tint);
void drawTextImgClipped(int slot, int y0, uint8_t tint, int clipY0, int clipY1);
void handleBitmap(const uint8_t *d, int n, bool androidFrame);

void drawHomeBattery();
void drawWaiting(int st);
void drawPairScreen();
void animateCat();
void updateRingTarget();
void animateRing();
void drawNavFrame();
void resetNavState();
void handleMessage(const uint8_t *d, int n);
void makeBleName();
void sendPendingAck();
