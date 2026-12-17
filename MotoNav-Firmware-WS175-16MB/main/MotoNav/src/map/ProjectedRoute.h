#pragma once
static void iceProjectedRoute(float a,float b,const IcePerspective::View &v,uint16_t color,int alpha,float extra=0,float offsetX=0,float offsetY=0,float widthFactor=1){
 if(b-a<.001f)return;
 IcePerspective::inkLayer.begin(gfx->getFramebuffer(),color,alpha,v.mapBottom,v.fadeForward,v.background,v.mapTop);
 const float reach=fmaxf(1800.f,466.f/v.nearScale);
 // Preserve real centre lines and progress. No invented bends or demo roads.
 for(int bi=0;bi*RB_STEP<routeN-1;bi++){
  int s=bi*RB_STEP,e=min(routeN-1,s+RB_STEP);if(e<=a||s>=b)continue;
  const int32_t *box=rbBox+4*bi;
  if(box[2]<v.cx-reach||box[0]>v.cx+reach||box[3]<v.cy-reach||box[1]>v.cy+reach)continue;
  float ua=fmaxf(a,float(s)),ub=fminf(b,float(e)),px,py;routePt(ua,px,py);
  auto emit=[&](float u){
   float wx,wy,x0,y0,x1,y1,w;routePt(u,wx,wy);
   if(v.segment(px,py,wx,wy,x0,y0,x1,y1,w))IcePerspective::inkLayer.segment(x0+offsetX,y0+offsetY,x1+offsetX,y1+offsetY,fmaxf(1.2f,w*widthFactor+extra));
   px=wx;py=wy;
  };
  for(int k=(int)floorf(ua)+1;k<ub;k++)emit(float(k));emit(ub);
 }
 IcePerspective::inkLayer.finish();
}
