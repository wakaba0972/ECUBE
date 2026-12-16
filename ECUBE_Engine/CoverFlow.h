#pragma once
#include "Animation.h"
#include <math.h>
// Static icon covers, rendered directly into strips; no full framebuffer or live thumbnails.
class CoverFlow:public Animation {
 int ids[5]={0,0,0,0,0}; float offset=0, zoom=0;
 public:
 bool begin() override{return true;}
 void choose(int id,int delta);
 void setZoom(float value){zoom=value<0?0:value>1?1:value;}
 bool moving()const{return fabsf(offset)>.005f;}
 void update(float dt) override;
 void snapshot() override{}
 void renderStrip(uint16_t* out,int y) override;
};
