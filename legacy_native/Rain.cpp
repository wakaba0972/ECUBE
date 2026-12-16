#include "Animation.h"
#include <math.h>
#include "SmoothGlyph.h"
#include <string.h>
namespace { class Rain final:public Animation {
 struct Column {float head,speed;int length;uint8_t glyph[15];};
 Column live[20], view[20];
 void reset(Column& c){c.head=-float(random(0,20));c.speed=random(8,23);c.length=random(5,15);for(auto& g:c.glyph)g=random(33,127);}
 public:
 bool begin() override {for(auto& c:live) {reset(c);c.head=random(0,15);}return true;}
 void update(float dt) override {for(auto& c:live){int old=int(floorf(c.head));c.head+=c.speed*dt;if(int(floorf(c.head))!=old){for(int j=14;j>0;--j)c.glyph[j]=c.glyph[j-1];c.glyph[0]=random(33,127);}if(c.head-c.length>15)reset(c);}}
 void snapshot() override {memcpy(view,live,sizeof(view));}
 void renderStrip(uint16_t* out,int y) override {memset(out,0,240*16*2);for(int x=0;x<20;++x){const auto& c=view[x];for(int j=0;j<c.length;++j){int yy=int(floorf(c.head))*16-j*16;if(yy+14<=y||yy>=y+16)continue;int v=255*(c.length-j)/c.length;uint16_t color=j==0?rgb(190,255,220):rgb(0,v,v/5);smoothglyph::draw(out,y,x*12,yy,10,14,c.glyph[j],color,true);}}}

}; }
Animation* makeRain(){return new(std::nothrow) Rain;}
