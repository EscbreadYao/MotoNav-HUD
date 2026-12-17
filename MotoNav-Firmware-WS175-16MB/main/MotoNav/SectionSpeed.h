#pragma once
static int sectionAverage=-1,sectionLimit=0;
static bool sectionEstimated=false,sectionActive=false;
static uint32_t sectionAt=0,sectionEpoch=0;

// First quadrant, beside the widest junction card and inside the north marker track.
static constexpr int SECTION_SPEED_X = 385;
static constexpr int SECTION_SPEED_Y = 196;
static constexpr int SECTION_SPEED_RADIUS = 26;
static constexpr uint16_t SECTION_SPEED_BLUE = 0x025B;
static constexpr uint16_t SECTION_SPEED_GREY = 0x4A69;

static void clearSectionSpeed() {
  if (sectionActive) navDirty = true;
  sectionActive = false;
  sectionAverage = -1;
  sectionAt = 0;
}

static void expireSectionSpeed() {
  if (sectionActive && (!bleConnected || !bleAuthed || !inNav ||
      sectionEpoch != mediaConnectionEpoch || millis() - sectionAt > 8000)) {
    clearSectionSpeed();
  }
}

static bool sectionSpeedCommand(const String &message) {
  if(!message.startsWith("#AVG"))return false;
  clearSectionSpeed();
  if(message=="#AVG")return true;
  int average,limit,remaining,estimated,used=0;
  if(bleAuthed && inNav && sscanf(message.c_str(),"#AVG,%d,%d,%d,%d%n",&average,&limit,&remaining,&estimated,&used)==4 &&
     used==(int)message.length() && average>=-1 && average<=300 && limit>=0 && limit<=300 &&
     remaining>=0 && remaining<=1000000 && (estimated==0 || estimated==1)) {
    sectionAverage=average;sectionLimit=limit;sectionEstimated=estimated!=0;
    sectionActive=true;sectionAt=millis();sectionEpoch=mediaConnectionEpoch;
  }
  navDirty=true;return true;
}
static void drawSectionSpeed() {
  if (!sectionActive) return;
  const bool known = sectionAverage >= 0;
  const bool over = sectionLimit > 0 && sectionAverage > sectionLimit;
  const uint16_t color = known ? (over ? C_SIGNRED : SECTION_SPEED_BLUE) : SECTION_SPEED_GREY;
  const int size = sectionAverage >= 100 ? 2 : 3;
  const String value = known ? String(sectionAverage) : String("--");
  aaDisc(SECTION_SPEED_X, SECTION_SPEED_Y, SECTION_SPEED_RADIUS, 0x2104);
  aaDisc(SECTION_SPEED_X, SECTION_SPEED_Y, SECTION_SPEED_RADIUS - 3, C_WHITE);
  printCentered(value, SECTION_SPEED_X, SECTION_SPEED_Y - 2 - size * 4, size, color);
  printCentered(sectionEstimated ? "AVG~" : "AVG", SECTION_SPEED_X, SECTION_SPEED_Y + 10, 1, SECTION_SPEED_GREY);
}
