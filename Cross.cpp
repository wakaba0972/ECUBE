#include "Animation.h"
#include "SmoothGlyph.h"
#include <math.h>
#include <string.h>
namespace {
// ASCII raster: 40 columns x 30 rows, antialiased 5x7 glyphs in 6x8 cells.
constexpr int NX=40, NY=30, CW=6, CH=8;
constexpr float SPEED_Y=0.85f, SPEED_X=0.42f, CAMERA=7.0f, FOCAL=300.0f;
constexpr float PI2=6.28318530718f;
struct V {float x,y,z;};
struct Box {V lo,hi;};
// Extruded Latin cross. Two overlapping boxes, no internal surfaces visible.
constexpr Box boxes[]={{{-.43f,-1.65f,-.36f},{.43f,1.65f,.36f}},{{-1.18f,.32f,-.36f},{1.18f,1.04f,.36f}}};
struct Cell {uint8_t glyph,light;};
V inverseRotate(V p,float cx,float sx,float cy,float sy){
  V q={cy*p.x-sy*p.z,p.y,sy*p.x+cy*p.z};
  return {q.x,cx*q.y+sx*q.z,-sx*q.y+cx*q.z};
}
// Ray/axis-aligned box slab intersection. Return first visible face normal.
bool hit(V o,V d,const Box& b,float& t,V& normal){
  float origin[]={o.x,o.y,o.z},dir[]={d.x,d.y,d.z};
  float lo[]={b.lo.x,b.lo.y,b.lo.z},hi[]={b.hi.x,b.hi.y,b.hi.z};
  float nearT=0.0f,farT=100.0f; int axis=-1;float sign=0;
  for(int i=0;i<3;++i){
    if(fabsf(dir[i])<1e-7f){if(origin[i]<lo[i]||origin[i]>hi[i])return false;continue;}
    float a=(lo[i]-origin[i])/dir[i],c=(hi[i]-origin[i])/dir[i],s=-1;
    if(a>c){float tmp=a;a=c;c=tmp;s=1;}
    if(a>nearT){nearT=a;axis=i;sign=s;}
    if(c<farT)farT=c;
    if(nearT>farT)return false;
  }
  if(axis<0||farT<=0)return false;
  t=nearT;normal={0,0,0};if(axis==0)normal.x=sign;else if(axis==1)normal.y=sign;else normal.z=sign;return true;
}
class Cross final: public Animation {
 Cell live[NX*NY],view[NX*NY];float ax=0,ay=0;
 void project(){
   const float cx=cosf(ax),sx=sinf(ax),cy=cosf(ay),sy=sinf(ay);
   const V origin=inverseRotate({0,0,-CAMERA},cx,sx,cy,sy);
   // Fixed camera-space light; inverse-transform it with the rays.
   const V light=inverseRotate({-.45f,.65f,-.612372f},cx,sx,cy,sy);
   constexpr char ramp[]=".:-=+*#%@";
   for(int y=0;y<NY;++y)for(int x=0;x<NX;++x){
     Cell& cell=live[y*NX+x];cell={0,0};
     V d=inverseRotate({((x+.5f)*CW-120)/FOCAL,(120-(y+.5f)*CH)/FOCAL,1},cx,sx,cy,sy);
     float best=100;V n={0,0,0};
     for(const auto& box:boxes){float t;V face;if(hit(origin,d,box,t,face)&&t<best){best=t;n=face;}}
     if(best>=100)continue;
     float diffuse=fmaxf(0,n.x*light.x+n.y*light.y+n.z*light.z);
     float shade=.20f+.80f*diffuse;
     int idx=int(shade*8+.5f);if(idx>8)idx=8;
     cell={uint8_t(ramp[idx]),uint8_t(100+155*shade)};
   }
 }
 public:
 bool begin() override {ax=.20f;ay=.35f;project();return true;}
 void update(float dt) override {ax=fmodf(ax+SPEED_X*dt,PI2);ay=fmodf(ay+SPEED_Y*dt,PI2);project();}
 void snapshot() override {memcpy(view,live,sizeof(view));}
 void renderStrip(uint16_t* out,int y) override {
   memset(out,0,LCD_W*STRIP*sizeof(uint16_t));
   for(int row=y/CH;row<NY&&row*CH<y+STRIP;++row)for(int col=0;col<NX;++col){
     const Cell c=view[row*NX+col];if(!c.glyph)continue;
     const uint16_t color=rgb(c.light,c.light,c.light);
     smoothglyph::draw(out,y,col*CW,row*CH,5,7,c.glyph,color);
   }
 }
};
}
Animation* makeCross(){return new(std::nothrow) Cross;}
