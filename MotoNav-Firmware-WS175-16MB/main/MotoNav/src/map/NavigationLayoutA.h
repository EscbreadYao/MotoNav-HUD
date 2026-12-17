#pragma once
// One coordinate contract for the ground origin and the independent text band.
// The legacy layout remains the default for every previously accepted theme.
namespace NavigationLayoutA {
static constexpr int MapBottom=338, PlayerY=316, RoadTop=342;
static constexpr int RoadInkHeight=33, RoadWidth=320;
static constexpr int FooterBaseline=420, FooterWidth=248;
static constexpr int GpsX=103, GpsY=284;
static constexpr int LimitX=393, LimitY=218, LimitRadius=29;
static constexpr int SignalX=377, SignalY=288, SignalRadius=29;
static_assert(PlayerY+16<MapBottom,"position marker stays inside the map");
static_assert(MapBottom<RoadTop,"road text never overlays live map geometry");
static_assert(RoadTop+RoadInkHeight+4<FooterBaseline-18,"road name and trip information have separate rows");
static_assert(GpsY+19<RoadTop,"GPS warning stays out of the text bands");
static_assert(LimitX-LimitRadius>20&&LimitY-LimitRadius>185,"limit stays clear of the guidance band");
}
