#pragma once
#include "Animation.h"
#include "SmoothGlyph.h"
#include "OtaTrialPolicy.h"
#include "Version.h"
#include <cstdio>
#include <cstring>
// A strip adapter: exercise the real scene renderer, then replace its pixels
// with the verification UI before the same SPI DMA transfer. No framebuffer.
class OtaVerifyScreen final : public Animation {
 Animation& scene;
 uint32_t elapsed, frames;
 void rect(uint16_t* out,int y,int l,int t,int r,int b,uint16_t c){
  for(int py=max(y,t);py<min(y+STRIP,b);++py)
   for(int x=l;x<r;++x)out[(py-y)*LCD_W+LCD_W-1-x]=c;
 }
 void text(uint16_t* out,int y,int top,const char* s,int w,int h,uint16_t c){
  int left=(LCD_W-(int(strlen(s))*(w+1)-1))/2;
  for(int i=0;s[i];++i)smoothglyph::draw(out,y,LCD_W-left-w-i*(w+1),top,w,h,s[i],c,true);
 }
 public:
 OtaVerifyScreen(Animation& a,uint32_t ms,uint32_t n):scene(a),elapsed(ms),frames(n){}
 bool begin() override{return true;}
 void update(float) override{}
 void snapshot() override{}
 void renderStrip(uint16_t* out,int y) override{
  scene.renderStrip(out,y);
  const auto dark=rgb(8,15,24),muted=rgb(140,165,185),green=rgb(100,255,150),white=rgb(235,245,255);
  for(int i=0;i<LCD_W*STRIP;++i)out[i]=dark;
  unsigned p=ota_trial::progress(elapsed,frames);
  char value[24];
  text(out,y,30,"VERIFYING UPDATE",10,16,green);
  text(out,y,56,"v" ECUBE_VERSION,10,16,white);
  snprintf(value,sizeof value,"%u%%",p);text(out,y,88,value,18,28,white);
  rect(out,y,24,130,216,144,rgb(45,65,80));
  rect(out,y,26,132,26+int(188*p/100),142,green);
  snprintf(value,sizeof value,"%lu / %lu s",(unsigned long)min(elapsed,ota_trial::HEALTH_MS)/1000,(unsigned long)ota_trial::HEALTH_MS/1000);
  text(out,y,157,value,10,15,muted);
  text(out,y,181,"SYSTEM CHECK",8,12,muted);
  text(out,y,211,"DO NOT POWER OFF",8,12,rgb(255,190,100));
 }
};
