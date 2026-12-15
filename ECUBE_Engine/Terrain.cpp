#include "Animation.h"
#include <math.h>
#include <string.h>

namespace {
// A fixed world-space height field, viewed by a moving perspective camera.
// Each quad is represented by its four edges; shared edges are drawn once.
constexpr int COLS=33, ROWS=36;
constexpr int MAX_LINES=ROWS*(COLS-1)+(ROWS-1)*COLS;
constexpr float SPEED=3.5f;       // world units per second
constexpr float NOISE_SCALE=0.125f;
constexpr float RELIEF=3.8f;
constexpr float CAMERA_H=4.8f;
constexpr float FOCAL=125.0f;
constexpr float PITCH_SIN=0.242f, PITCH_COS=0.97027f;
constexpr float NEAR_Z=2.0f;
constexpr float PERIOD=2048.0f;   // 256 / NOISE_SCALE; seamless noise repeat
struct Point { float x,y,z; };
struct Line { int16_t x0,y0,x1,y1; uint16_t color; };
struct Mesh { Line lines[MAX_LINES]; int count=0; };

class Terrain final: public Animation {
 uint8_t perm[512];
 Mesh live,view;
 Point points[ROWS][COLS];
 float travel=0;
 static float fade(float t){return t*t*t*(t*(t*6-15)+10);}
 static float mix(float a,float b,float t){return a+(b-a)*t;}
 static float grad(int h,float x,float y){switch(h&7){case 0:return x+y;case 1:return -x+y;case 2:return x-y;case 3:return -x-y;case 4:return x;case 5:return -x;case 6:return y;default:return -y;}}
 float noise(float x,float y) const {
  int ix=int(floorf(x)),iy=int(floorf(y));x-=ix;y-=iy;ix&=255;iy&=255;
  int a=perm[ix]+iy,b=perm[ix+1]+iy;float u=fade(x),v=fade(y);
  return mix(mix(grad(perm[a],x,y),grad(perm[b],x-1,y),u),mix(grad(perm[a+1],x,y-1),grad(perm[b+1],x-1,y-1),u),v);
 }
 float height(float x,float z) const {
  x*=NOISE_SCALE; z*=NOISE_SCALE;
  return RELIEF*(noise(x,z)+.42f*noise(x*2,z*2)+.16f*noise(x*4,z*4));
 }
 static bool clipTest(float p,float q,float& lo,float& hi){
  if(p==0) return q>=0;
  float r=q/p;
  if(p<0){if(r>hi)return false;if(r>lo)lo=r;}
  else {if(r<lo)return false;if(r<hi)hi=r;}
  return true;
 }
 static int clampPixel(float x,int max){int v=int(x+.5f);return v<0?0:(v>max?max:v);}
 void edge(Point a,Point b){
  // Clip in camera space before perspective division.
  if(a.z<NEAR_Z && b.z<NEAR_Z)return;
  if(a.z<NEAR_Z){float t=(NEAR_Z-a.z)/(b.z-a.z);a={mix(a.x,b.x,t),mix(a.y,b.y,t),NEAR_Z};}
  if(b.z<NEAR_Z){float t=(NEAR_Z-b.z)/(a.z-b.z);b={mix(b.x,a.x,t),mix(b.y,a.y,t),NEAR_Z};}
  float x=LCD_W*.5f+FOCAL*a.x/a.z,y=LCD_H*.5f-FOCAL*a.y/a.z;
  float dx=LCD_W*.5f+FOCAL*b.x/b.z-x,dy=LCD_H*.5f-FOCAL*b.y/b.z-y;
  float lo=0,hi=1;
  if(!clipTest(-dx,x,lo,hi)||!clipTest(dx,LCD_W-1-x,lo,hi)||!clipTest(-dy,y,lo,hi)||!clipTest(dy,LCD_H-1-y,lo,hi))return;
  float depth=(a.z+b.z)*.5f;
  float fog=1.0f-depth/43.0f; if(fog<.12f)fog=.12f;if(fog>1)fog=1;
  // Cyan-green wireframe, gradually dimmer near the horizon.
  uint16_t color=rgb(int(22*fog),int(245*fog),int(190*fog));
  if(live.count<MAX_LINES)live.lines[live.count++]={
   int16_t(clampPixel(x+lo*dx,LCD_W-1)),int16_t(clampPixel(y+lo*dy,LCD_H-1)),
   int16_t(clampPixel(x+hi*dx,LCD_W-1)),int16_t(clampPixel(y+hi*dy,LCD_H-1)),color};
 }
 void generate(){
  live.count=0;
  // Keep vertices on a fixed integer world lattice as the camera advances.
  // This prevents the mesh from merely deforming in place.
  float base=floorf(travel);
  for(int j=0;j<ROWS;++j){
   float wz=base+j+1, z=wz-travel;
   for(int i=0;i<COLS;++i){
    float x=i-(COLS-1)*.5f, y=height(x,wz)-CAMERA_H;
    points[j][i]={x,PITCH_COS*y+PITCH_SIN*z,PITCH_COS*z-PITCH_SIN*y};
   }
  }
  // Far to near, so nearby lines remain bright at intersections.
  for(int j=ROWS-1;j>=0;--j)for(int i=0;i<COLS;++i){
   if(i+1<COLS)edge(points[j][i],points[j][i+1]);
   if(j+1<ROWS)edge(points[j][i],points[j+1][i]);
  }
 }
 static void raster(const Line& l,uint16_t* out,int top){
  int bottom=top+STRIP-1;
  if((l.y0<top&&l.y1<top)||(l.y0>bottom&&l.y1>bottom))return;
  // Start from identical screen-clipped endpoints in every strip: no seams.
  int x=l.x0,y=l.y0,dx=abs(l.x1-x),dy=-abs(l.y1-y);
  int sx=x<l.x1?1:-1,sy=y<l.y1?1:-1,err=dx+dy;
  for(;;){
   if(y>=top&&y<=bottom)out[(y-top)*LCD_W+x]=l.color;
   if(x==l.x1&&y==l.y1)break;
   int e=2*err;if(e>=dy){err+=dy;x+=sx;}if(e<=dx){err+=dx;y+=sy;}
  }
 }
 public:
 bool begin() override {
  for(int i=0;i<256;++i)perm[i]=i;
  for(int i=255;i>0;--i){int j=random(i+1);uint8_t t=perm[i];perm[i]=perm[j];perm[j]=t;}
  memcpy(perm+256,perm,256);travel=0;generate();return true;
 }
 void update(float dt) override {travel+=dt*SPEED;if(travel>=PERIOD)travel-=PERIOD;generate();}
 void snapshot() override {view.count=live.count;memcpy(view.lines,live.lines,live.count*sizeof(Line));}
 void renderStrip(uint16_t* out,int y) override {memset(out,0,LCD_W*STRIP*sizeof(uint16_t));for(int i=0;i<view.count;++i)raster(view.lines[i],out,y);}
};
}
Animation* makeTerrain(){return new(std::nothrow) Terrain;}
