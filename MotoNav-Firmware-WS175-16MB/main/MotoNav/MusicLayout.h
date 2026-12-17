#pragma once
namespace MusicLayout {
constexpr int CenterX=233,DiscY=166,DiscRadius=128,LabelRadius=92;
constexpr int MaterialSide=DiscRadius*2+1;
constexpr int ControlSpacing=174,ControlY=258,ControlRadius=36,PlayRadius=30,ControlHitRadius=48;
constexpr int TimeY=414,TimeSize=2,NoticeY=395;
constexpr int TitleMaxHeight=40,ArtistMaxHeight=30,MetadataGap=8;
struct Metadata {int titleY,artistY,titleH,artistH;};
inline Metadata metadata(int titleH,int artistH){
 int th=titleH>0?titleH:38,ah=artistH>0?artistH:29;
 if(th>TitleMaxHeight)th=TitleMaxHeight;if(ah>ArtistMaxHeight)ah=ArtistMaxHeight;
 int top=(DiscY+DiscRadius+1+TimeY-th-ah-MetadataGap)/2;
 return {top,top+th+MetadataGap,th,ah};
}
}
