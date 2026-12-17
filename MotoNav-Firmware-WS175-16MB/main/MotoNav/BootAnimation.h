#pragma once
// Shared by both boards. Draws only into the existing 466 x 466 canvas.
// Stable brand IDs are also used by BootBrand.kt. No heap allocation or external files at runtime.
#include <stdint.h>
#include <math.h>
#include <string.h>
#include "resources/BrandLogos.h"
#include "resources/BrandTitles.h"

namespace BootAnimation {
static const int Size = 466;
static const uint32_t Duration = 2100;
struct Brand { const char *name; uint32_t color; };
static const Brand Brands[] = {
  {"MOTONAV",0x38E6C1}, {"HONDA",0xFF2838}, {"YAMAHA",0x5688FF},
  {"SUZUKI",0x4D9EFF}, {"KAWASAKI",0x79E52B}, {"BMW",0x63B8FF},
  {"DUCATI",0xF43C45}, {"KTM",0xFF841F}, {"TRIUMPH",0xEDF2F7},
  {"HARLEY-DAVIDSON",0xFF972F}, {"APRILIA",0xFF4148},
  {"CFMOTO",0x36D4D9}, {"QJMOTOR",0xFF424E}, {"VOGE",0x44B5FF},
  {"ZONTES",0x58D4F5}, {"BENELLI",0x55CD88},
  {"KOVE",0xFF3844}, {"HAOJUE",0xF2303C}, {"BENDA",0xECC878},
  {"CYCLONE",0xFF6B28}, {"GAOKIN",0xE2E8F0}, {"LONCIN",0x3E98FF}
};
static const int Count = sizeof(Brands) / sizeof(Brands[0]);
static const int Off = Count;
inline constexpr int valid(int id) { return id >= 0 && id <= Off ? id : 0; }
inline constexpr uint32_t duration(int) { return Duration; }
inline constexpr int parse(const char *s) {
  if (!s || !*s) return -1;
  int id = 0;
  for (int i = 0; s[i]; ++i) {
    if (i >= 2 || s[i] < '0' || s[i] > '9') return -1;
    id = id * 10 + s[i] - '0';
  }
  return id <= Off ? id : -1;
}
static_assert(valid(-1)==0 && valid(999)==0 && valid(Off)==Off,"Invalid stored brand must fall back");
static_assert(parse("0")==0 && parse("21")==21 && parse("22")==Off,"Stable protocol IDs");
static_assert(parse("")==-1 && parse("-1")==-1 && parse("23")==-1 && parse("1x")==-1 &&
              parse("999")==-1 && parse("1,2")==-1,"Reject malformed settings without a write");

inline uint16_t rgb(uint32_t c, float gain=1.f) {
  int r=(int)(((c>>16)&255)*gain);
  int g=(int)(((c>>8)&255)*gain);
  int b=(int)((c&255)*gain);
  if(r>255)r=255; if(g>255)g=255; if(b>255)b=255;
  return (uint16_t)(((r>>3)<<11)|((g>>2)<<5)|(b>>3));
}
inline float clamp(float n) { return n < 0 ? 0 : n > 1 ? 1 : n; }
inline float ease(float n) { n=clamp(n); return n*n*(3-2*n); }

class Painter {
  uint16_t *fb;
public:
  explicit Painter(uint16_t *p):fb(p){}
  void pixel(int x,int y,uint16_t c) {
    if ((unsigned)x < Size && (unsigned)y < Size) fb[y*Size+x]=c;
  }
  void light(int x,int y,uint16_t c) {
    if ((unsigned)x >= Size || (unsigned)y >= Size) return;
    uint16_t old=fb[y*Size+x];
    uint16_t r=(old&0xF800)>(c&0xF800)?old&0xF800:c&0xF800;
    uint16_t g=(old&0x07E0)>(c&0x07E0)?old&0x07E0:c&0x07E0;
    uint16_t b=(old&0x001F)>(c&0x001F)?old&0x001F:c&0x001F;
    fb[y*Size+x]=r|g|b;
  }
  void line(float ax,float ay,float bx,float by,float width,uint32_t color,float gain=1.f) {
    float vx=bx-ax,vy=by-ay,den=vx*vx+vy*vy;
    float r=width*.5f;
    int x0=(int)floorf(fminf(ax,bx)-r-1),x1=(int)ceilf(fmaxf(ax,bx)+r+1);
    int y0=(int)floorf(fminf(ay,by)-r-1),y1=(int)ceilf(fmaxf(ay,by)+r+1);
    for(int y=y0;y<=y1;++y) for(int x=x0;x<=x1;++x) {
      float t=den>0 ? clamp(((x-ax)*vx+(y-ay)*vy)/den):0;
      float dx=x-ax-t*vx,dy=y-ay-t*vy;
      float a=clamp(r+.5f-sqrtf(dx*dx+dy*dy));
      if(a>0) light(x,y,rgb(color,gain*a));
    }
  }
  void arc(float cx,float cy,float radius,float start,float end,float width,uint32_t color,float gain=1.f) {
    const float rad=.01745329252f;
    for(float a=start;a<end;a+=3) {
      float b=fminf(a+3,end);
      line(cx+cosf(a*rad)*radius,cy+sinf(a*rad)*radius,
           cx+cosf(b*rad)*radius,cy+sinf(b*rad)*radius,width,color,gain);
    }
  }
};

inline void drawBadge(Painter &p,int id,float gain,uint32_t ms) {
  if(gain <= 0.002f) return;
  if(id > 0 && id <= BrandLogos::Count) {
    const BrandLogos::Logo &logo=BrandLogos::Logos[id-1];
    // Dead-center official native brand logo on 466x466 round AMOLED (no extra appended text!)
    const int x0=(Size-logo.w)/2, y0=(Size-logo.h)/2;
    uint32_t position=0;
    for(unsigned i=0;i<logo.pairs;++i) {
      uint16_t count=logo.data[i*2], color=logo.data[i*2+1];
      uint16_t faded=((int)(((color>>11)&31)*gain)<<11) |
                     ((int)(((color>>5)&63)*gain)<<5) | (int)((color&31)*gain);
      if(faded) {
        for(unsigned j=0;j<count;++j) {
          uint32_t offset=position+j;
          p.pixel(x0+offset%logo.w,y0+offset/logo.w,faded);
        }
      }
      position+=count;
    }
    return;
  }
  uint32_t color=Brands[0].color;
  // Default MotoNav minimalist motorcycle emblem (fades in smoothly without outer bezel)
  p.arc(168,204,28,0,360,3,0xD7E4ED,gain);
  p.arc(300,204,28,0,360,3,0xD7E4ED,gain);
  p.arc(168,204,19,ms*.15f,ms*.15f+220,1,color,gain*.8f);
  p.arc(300,204,19,ms*.15f,ms*.15f+220,1,color,gain*.8f);
  p.line(168,204,205,159,3,color,gain);
  p.line(205,159,238,204,3,color,gain);
  p.line(168,204,238,204,3,color,gain);
  p.line(238,204,274,160,3,color,gain);
  p.line(274,160,300,204,4,0xEDF6FF,gain);
  p.line(274,160,264,141,3,0xEDF6FF,gain);
  p.line(264,141,248,141,3,0xEDF6FF,gain);
  p.line(202,157,227,149,5,0xEDF6FF,gain);
  p.line(227,149,254,157,5,0xEDF6FF,gain);
  p.line(179,153,202,157,5,0xEDF6FF,gain);
  p.line(177,153,164,143,3,color,gain);
  p.line(210,174,237,174,4,0xEDF6FF,gain);
  p.line(214,182,235,182,3,0xEDF6FF,gain);
  p.line(218,190,232,190,3,0xEDF6FF,gain);
  p.line(285,155,295,155,4,color,gain);
}

inline void drawTitle(Painter &p,int id,int centerY,uint32_t color,float gain) {
  if(gain <= 0.002f || id < 0 || id >= BrandTitles::Count) return;
  const BrandTitles::Title &t = BrandTitles::Titles[id];
  const int x0 = (Size - t.w) / 2;
  const int y0 = centerY - t.h / 2;
  const float br = ((color >> 16) & 255) * (gain / 255.0f);
  const float bg = ((color >> 8) & 255) * (gain / 255.0f);
  const float bb = (color & 255) * (gain / 255.0f);
  uint32_t pos = 0;
  for(unsigned i = 0; i < t.pairs; ++i) {
    uint8_t count = t.data[i * 2];
    uint8_t alpha = t.data[i * 2 + 1];
    if(alpha) {
      int r = (int)(br * alpha); if(r > 255) r = 255;
      int g = (int)(bg * alpha); if(g > 255) g = 255;
      int b = (int)(bb * alpha); if(b > 255) b = 255;
      uint16_t c = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
      if(c) {
        for(unsigned j = 0; j < count; ++j) {
          uint32_t off = pos + j;
          p.pixel(x0 + (int)(off % t.w), y0 + (int)(off / t.w), c);
        }
      }
    }
    pos += count;
  }
}

inline void render(uint16_t *fb,uint32_t ms,int id) {
  if(!fb) return;
  memset(fb,0,Size*Size*sizeof(uint16_t));
  id=valid(id);
  if(id==Off) return;
  Painter p(fb);
  // Pure dark-to-bright smooth fade-in (no outer ring, no appended text on brand logos)
  const float fadeOut = 1.0f - ease((ms - 1800.0f) / 300.0f);
  const float logoGain = ease(ms / 1050.0f) * fadeOut;
  drawBadge(p, id, logoGain, ms);
  if (id == 0) {
    // Only MotoNav default emblem keeps its own MOTONAV wordmark
    const float titleGain = ease((ms - 180.0f) / 950.0f) * fadeOut;
    drawTitle(p, 0, 298, Brands[0].color, titleGain);
  }
}
} // namespace BootAnimation
