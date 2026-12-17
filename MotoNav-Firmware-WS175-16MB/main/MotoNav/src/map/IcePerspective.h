#pragma once
// Ground-plane perspective only. No building height or fake city geometry.
namespace IcePerspective {
static constexpr int Width=466,Height=466,Center=233;
static constexpr int MapTop=155,MapBottom=362,PlayerY=340;
struct View {
 float cx=0,cy=0,cs=1,sn=0,nearScale=1.32f;
 bool tilted=true,fadeForward=false;
 uint16_t background=0;
 float playerY=PlayerY;
 int mapBottom=MapBottom,mapTop=MapTop;
 float horizonY=125.f;
 float slope()const{return nearScale*(tilted?.78f:1.f);}
 float depth()const{return (playerY-horizonY)/slope();}
 bool local(float right,float forward,float &x,float &y)const{
  float den=tilted?1+forward/depth():1;
  if(!isfinite(den)||den<.2f)return false;
  x=Center+nearScale*right/den;y=playerY-slope()*forward/den;
  return isfinite(x)&&isfinite(y);
 }
 bool world(float wx,float wy,float &x,float &y)const{
  float dx=wx-cx,dy=wy-cy;return local(dx*cs-dy*sn,dx*sn+dy*cs,x,y);
 }
 bool row(int y,float x,float &wx,float &wy,float &stepRight)const{
  float delta=playerY-(y+.5f);
  float den=tilted?1-delta/(playerY-horizonY):1;
  if(den<=.1f)return false;
  float forward=delta/(slope()*den),right=(x+.5f-Center)/(nearScale*den);
  if(mapTop!=0&&(forward>1200||forward< -45))return false;
  wx=cx+right*cs+forward*sn;wy=cy-right*sn+forward*cs;
  stepRight=1/(nearScale*den);return true;
 }
 // Clip the original world segment to a finite camera-depth interval before
 // projecting. Its centre line stays exactly on the supplied route.
 bool segment(float ax,float ay,float bx,float by,float &x0,float &y0,float &x1,float &y1,float &width)const{
  float dx=ax-cx,dy=ay-cy,r0=dx*cs-dy*sn,f0=dx*sn+dy*cs;
  dx=bx-cx;dy=by-cy;float r1=dx*cs-dy*sn,f1=dx*sn+dy*cs;
  if(!isfinite(r0)||!isfinite(r1)||!isfinite(f0)||!isfinite(f1))return false;
  if(mapTop==0&&!tilted){width=11.5f;return local(r0,f0,x0,y0)&&local(r1,f1,x1,y1);}
  if((f0< -45&&f1< -45)||(f0>1200&&f1>1200))return false;
  if(f0< -45){float t=(-45-f0)/(f1-f0);r0+=(r1-r0)*t;f0=-45;}
  if(f1< -45){float t=(-45-f1)/(f0-f1);r1+=(r0-r1)*t;f1=-45;}
  if(f0>1200){float t=(1200-f0)/(f1-f0);r0+=(r1-r0)*t;f0=1200;}
  if(f1>1200){float t=(1200-f1)/(f0-f1);r1+=(r0-r1)*t;f1=1200;}
  if(!local(r0,f0,x0,y0)||!local(r1,f1,x1,y1))return false;
  float den=tilted?1+(f0+f1)*.5f/depth():1;
  width=fmaxf(6.5f,fminf(13.5f,11.5f/den));return true;
 }
};
static int16_t discLeft[466],discRight[466];static bool discReady=false;
static void prepareDisc(){
 if(discReady)return;
 for(int y=0;y<466;y++){
  float dy=y+.5f-233,half=sqrtf(fmaxf(0,233.f*233-dy*dy));
  discLeft[y]=max(0,(int)ceilf(233-half-.5f));discRight[y]=min(465,(int)floorf(233+half-.5f));
 }
 discReady=true;
}
static int fade(int y){return 255;}
}
