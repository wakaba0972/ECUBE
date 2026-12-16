#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "RasterNoise.h"
// Shared bounded native ASCII rasterizer. All coordinates are logical cells or world units.
namespace ecube {
constexpr int W=80,H=60,N=W*H;
struct Vec {float x,y,z;};
inline Vec sub(Vec a,Vec b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Vec cross(Vec a,Vec b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
// Inputs are finite at the Lua boundary. Avoid libm min/max calls in inner loops.
inline float lo(float a,float b){return a<b?a:b;}
inline float hi(float a,float b){return a>b?a:b;}
inline float clamp(float x,float a,float b){return x<a?a:x>b?b:x;}
inline float smooth(float v){v=clamp(v,0,1);return v*v*(3-2*v);}
inline int ceilCell(float x){int i=int(x);return i+(x>i);}
inline int floorCell(float x){int i=int(x);return i-(x<i);}
constexpr unsigned TRIANGLE_LIMIT=8500;
constexpr unsigned CELL_TEST_LIMIT=180000;
// Persistent unit-ring geometry; rebuild only when tessellation changes.
struct RingCache {
 int n=0;float co[64],si[64];
 void ensure(int sides){if(n==sides)return;n=sides;for(int j=0;j<n;j++){float a=6.28318530718f*j/n;co[j]=cosf(a);si[j]=sinf(a);}}
};
struct RingBank {
 RingCache slots[3];unsigned next=0;
 const RingCache& get(int n){for(auto& r:slots)if(r.n==n)return r;auto& r=slots[next];next=(next+1)%3;r.ensure(n);return r;}
};
struct LatheCache {
 RingCache ring;int levels=0,fa=0,fb=0;float exponent=0,a=0,b=0;
 float x[64],z[64],key[64],profile[17],skirt[17],tip[17];
 float viewX[64],viewZcos[64],viewZsin[64],illumination[64];
 float oldCA=0,oldSA=0,oldCE=0,oldSE=0;bool cameraValid=false,paletteValid=false;
 uint16_t paletteColor=0,palette[32];
 void ensure(int sides,int lev,float exp,float aa,int f1,float bb,int f2){
  if(ring.n!=sides||a!=aa||b!=bb||fa!=f1||fb!=f2){cameraValid=false;ring.ensure(sides);a=aa;b=bb;fa=f1;fb=f2;for(int j=0;j<sides;j++){float t=6.28318530718f*j/sides;float sc=hi(.1f,1-.6f*a+a*cosf(t*fa)+b*sinf(t*fb));x[j]=sc*ring.co[j];z[j]=sc*ring.si[j];key[j]=hi(0.f,-.72f*ring.co[j]-.69f*ring.si[j]);}}
  if(levels!=lev||exponent!=exp){levels=lev;exponent=exp;for(int k=0;k<=levels;k++){float u=float(k)/levels;profile[k]=powf(1-u,exponent);skirt[k]=smooth((u-.5f/levels)/.17f);tip[k]=1-.2f*u;}}
 }
 void prepareView(float ca,float sa,float ce,float se){
  if(cameraValid&&oldCA==ca&&oldSA==sa&&oldCE==ce&&oldSE==se)return;
  cameraValid=true;oldCA=ca;oldSA=sa;oldCE=ce;oldSE=se;
  for(int j=0;j<ring.n;j++){viewX[j]=ca*x[j]-sa*z[j];float v=sa*x[j]+ca*z[j];viewZcos[j]=ce*v;viewZsin[j]=se*v;float facing=hi(0.f,-(sa*ring.co[j]+ca*ring.si[j]));illumination[j]=.06f+.46f*facing+.60f*key[j];}
 }
 void preparePalette(uint16_t c){
  if(paletteValid&&paletteColor==c)return;paletteValid=true;paletteColor=c;
  int rr=(c>>11)*255/31,gg=((c>>5)&63)*255/63,bb=(c&31)*255/31;
  for(int k=0;k<32;k++){float f=k/31.f;int r=int(clamp(2+rr*f,0,255)),g=int(clamp(24+(gg-24)*f,0,255)),b=int(clamp(10+bb*f,0,255));palette[k]=uint16_t(((r&248)<<8)|((g&252)<<3)|(b>>3));}
 }
};
struct DiscCache {
 RingCache ring;float x[64],z[64],height[64],light[64];
 void ensure(int sides){if(ring.n==sides)return;ring.ensure(sides);for(int j=0;j<sides;j++){float a=6.28318530718f*j/sides;float r=1+.035f*cosf(5*a)+.025f*sinf(7*a);x[j]=r*ring.co[j];z[j]=r*ring.si[j];height[j]=cosf(3*a);light[j]=.09f*hi(0.f,-ring.co[j]);}}
};
struct LatitudeCache {
 int bands=0;float cr[17],sr[17];
 void ensure(int b){if(bands==b)return;bands=b;for(int i=0;i<=b;i++){float a=-1.5707963268f+3.1415926536f*i/b;cr[i]=cosf(a);sr[i]=sinf(a);}}
};
struct LatitudeBank {
 LatitudeCache slots[3];unsigned next=0;
 const LatitudeCache& get(int n){for(auto& c:slots)if(c.bands==n)return c;auto& c=slots[next];next=(next+1)%3;c.ensure(n);return c;}
};
inline uint16_t color(int r,int g,int b){return uint16_t(((r&248)<<8)|((g&252)<<3)|(b>>3));}
inline uint16_t shade(uint16_t c,float k){return uint16_t((int((c>>11)*k)<<11)|(int(((c>>5)&63)*k)<<5)|int((c&31)*k));}
struct Cell {uint16_t color; uint8_t glyph;};
struct Projected {float x,y,q;};
// Affine 3x4 matrix, row-major; column vectors. Composition: parent * child.
struct Matrix {
 float m[3][4];
 static Matrix identity(){return {{{1,0,0,0},{0,1,0,0},{0,0,1,0}}};}
 static Matrix trs(Vec p,Vec r,float scale){
  if(r.x==0&&r.y==0&&r.z==0)return {{{scale,0,0,p.x},{0,scale,0,p.y},{0,0,scale,p.z}}};
  float cx=cosf(r.x),sx=sinf(r.x),cy=cosf(r.y),sy=sinf(r.y),cz=cosf(r.z),sz=sinf(r.z);
  return {{{scale*cz*cy,scale*(cz*sy*sx-sz*cx),scale*(cz*sy*cx+sz*sx),p.x},
           {scale*sz*cy,scale*(sz*sy*sx+cz*cx),scale*(sz*sy*cx-cz*sx),p.y},
           {-scale*sy,scale*cy*sx,scale*cy*cx,p.z}}};
 }
 bool valid()const{for(int i=0;i<3;i++)for(int j=0;j<4;j++)if(!isfinite(m[i][j])||fabsf(m[i][j])>1024.f)return false;return true;}
 Vec apply(Vec v)const{return {m[0][0]*v.x+m[0][1]*v.y+m[0][2]*v.z+m[0][3],m[1][0]*v.x+m[1][1]*v.y+m[1][2]*v.z+m[1][3],m[2][0]*v.x+m[2][1]*v.y+m[2][2]*v.z+m[2][3]};}
 Matrix operator*(const Matrix& b)const{Matrix out{};for(int i=0;i<3;i++)for(int j=0;j<4;j++){for(int k=0;k<3;k++)out.m[i][j]+=m[i][k]*b.m[k][j];if(j==3)out.m[i][j]+=m[i][3];}return out;}
};
class Raster {
 public:
 Cell live[N]{},view[N]{};
 uint16_t depth[N]{};
 float ca=1,sa=0,ce=1,se=0,distance=10,focal=340,center=0,screenX=40,screenY=30;
 unsigned budget=0,cellTests=0,rasterized=0,culled=0,points=0;
 bool saturated=false;
 // Detail 0 is full requested mesh. Higher levels only reduce sub-cell tessellation.
 unsigned lod=0;
 LatheCache latheCache;DiscCache discCache;LatitudeBank latitudeBank;
 RingBank ringBank;
 float fx=340.f/3,fy=340.f/4;
 float leftNorm=120.185f,rightNorm=120.185f,topNorm=90.139f,bottomNorm=90.139f;
 float modelScale()const{return transformed?cachedModelScale:1.f;}
 // Conservative sphere/frustum plane rejection. The radius encloses all
 // generated vertices. Crossing a plane is never treated as outside.
 bool outside(Vec centerPos,float radius){
  auto p=world(centerPos);radius*=modelScale();float x=ca*p.x-sa*p.z,z=sa*p.x+ca*p.z,y=p.y-center;
  float zz=distance+ce*z-se*y,yy=ce*y+se*z;
  bool reject=zz+radius<.4f||fx*x+screenX*zz < -radius*leftNorm||
   (W-screenX)*zz-fx*x < -radius*rightNorm||screenY*zz-fy*yy < -radius*topNorm||
   (H-screenY)*zz+fy*yy < -radius*bottomNorm;
  if(reject)++culled;return reject;
 }
 int lodSides(Vec p,float radius,int requested,int minimum)const{
  if(!lod)return requested;
  auto a=project(world(p));if(a.q<=0)return requested;
  float scale=modelScale();
  float pixels=radius*scale*fx*a.q/32768.f;
  int target=int(6.2831853f*pixels/(lod==1?.85f:1.25f))+1;target=(target+7)&~7;
  if(target<minimum)target=minimum;if(target>requested)target=requested;
  return target;
 }
 Matrix model=Matrix::identity();bool transformed=false,translationOnly=false;float cachedModelScale=1;
 int lodBands(Vec p,float radius,int requested)const{
  if(!lod)return requested;auto q=project(world(p));if(q.q<=0)return requested;
  float cells=radius*modelScale()*fy*q.q/32768.f;
  // Sub-cell angular intervals only. Full LOD keeps the original geometry.
  int n=ceilCell(3.14159265f*cells/(lod==1?.85f:1.25f));int minimum=lod==1?4:3;
  return int(lo(requested,hi(minimum,n)));
 }
 Vec lightDir{.35f,.84f,-.41f};float ambient=.62f;
 void setModel(const Matrix& m){model=m;transformed=true;
  translationOnly=m.m[0][0]==1&&m.m[1][1]==1&&m.m[2][2]==1&&m.m[0][1]==0&&m.m[0][2]==0&&m.m[1][0]==0&&m.m[1][2]==0&&m.m[2][0]==0&&m.m[2][1]==0;
  cachedModelScale=translationOnly?1.f:sqrtf(m.m[0][0]*m.m[0][0]+m.m[1][0]*m.m[1][0]+m.m[2][0]*m.m[2][0]);
 }
 void resetModel(){transformed=false;}
 void light(Vec d,float a){float n=sqrtf(d.x*d.x+d.y*d.y+d.z*d.z);if(n>.0001f)lightDir={d.x/n,d.y/n,d.z/n};ambient=a;}
 Vec world(Vec v)const{if(!transformed)return v;if(translationOnly)return {v.x+model.m[0][3],v.y+model.m[1][3],v.z+model.m[2][3]};return model.apply(v);}
 void clear(){memset(live,0,sizeof live);memset(depth,0,sizeof depth);budget=cellTests=rasterized=culled=points=0;saturated=false;resetModel();}
 void snapshot(){memcpy(view,live,sizeof view);}
 void camera(float yaw,float pitch,float dist,float focus,float cy,float sx=40,float sy=30){ca=cosf(yaw);sa=sinf(yaw);ce=cosf(pitch);se=sinf(pitch);distance=dist;focal=focus;fx=focus/3;fy=focus/4;center=cy;screenX=sx;screenY=sy;leftNorm=sqrtf(fx*fx+sx*sx);rightNorm=sqrtf(fx*fx+(W-sx)*(W-sx));topNorm=sqrtf(fy*fy+sy*sy);bottomNorm=sqrtf(fy*fy+(H-sy)*(H-sy));}
 void pixel(int x,int y,float q,uint8_t g,uint16_t c){if(x<0||x>=W||y<0||y>=H||q<0||!isfinite(q))return;unsigned i=y*W+x;uint16_t d=uint16_t(clamp(q,0,65535));if(d<depth[i])return;depth[i]=d;live[i]={c,g};}
 Projected projectFast(Vec p)const{float x=ca*p.x-sa*p.z,z=sa*p.x+ca*p.z,y=p.y-center;float zz=distance+ce*z-se*y;if(zz<.4f)return {0,0,-1};float q=1/zz;return {screenX+fx*x*q,screenY-fy*(ce*y+se*z)*q,q*32768};}
 Projected project(Vec p)const{if(!isfinite(p.x)||!isfinite(p.y)||!isfinite(p.z)||fabsf(p.x)>10000||fabsf(p.y)>10000||fabsf(p.z)>10000)return {0,0,-1};return projectFast(p);}
 bool occluded(Projected p,float bias=0)const{if(p.q<=0||p.x<0||p.x>=W||p.y<0||p.y>=H)return true;return p.q+bias<depth[int(p.y)*W+int(p.x)];}
 void rect(int x,int y,int w,int h,float q,uint8_t g,uint16_t c){
  int x0=x<0?0:x,y0=y<0?0:y,x1=x+w>W?W:x+w,y1=y+h>H?H:y+h;
  if(x0>=x1||y0>=y1||saturated)return;cellTests+=unsigned(x1-x0)*unsigned(y1-y0);if(cellTests>CELL_TEST_LIMIT){saturated=true;return;}uint16_t d=uint16_t(clamp(q,0,65535));
  for(int yy=y0;yy<y1;++yy)for(int xx=x0;xx<x1;++xx){unsigned i=yy*W+xx;if(d>=depth[i]){depth[i]=d;live[i]={c,g};}}
 }
 void point(Vec p,uint8_t g,uint16_t c){++points;auto a=project(world(p));if(a.q>0&&a.x>=0&&a.x<W&&a.y>=0&&a.y<H)pixel(int(a.x),int(a.y),a.q,g,c);}
 void line(Vec a,Vec b,uint8_t g,uint16_t c){auto p=project(world(a)),q=project(world(b));if(p.q<=0||q.q<=0)return;int n=int(clamp(ceilf(fmaxf(fabsf(p.x-q.x),fabsf(p.y-q.y))),1,160));float inv=1.f/n;for(int i=0;i<=n;i++){float t=i==n?1.f:i*inv;pixel(int(p.x+(q.x-p.x)*t),int(p.y+(q.y-p.y)*t),p.q+(q.q-p.q)*t,g,c);}}
 uint16_t triangleColor(Vec v0,Vec v1,Vec v2,uint16_t c)const{
  auto n=cross(sub(v1,v0),sub(v2,v0));float mag=sqrtf(n.x*n.x+n.y*n.y+n.z*n.z);float k=mag>0?ambient+(1-ambient)*fabsf((lightDir.x*n.x+lightDir.y*n.y+lightDir.z*n.z)/mag):1;
  return shade(c,clamp(k,.35f,1));
 }
 void triangle(Vec v0,Vec v1,Vec v2,uint8_t g,uint16_t c){
  if(saturated)return;v0=world(v0);v1=world(v1);v2=world(v2);auto a=project(v0),b=project(v1),d=project(v2);if(a.q<=0||b.q<=0||d.q<=0)return;
  projectedTriangle(a,b,d,g,triangleColor(v0,v1,v2,c));
 }
 // Screen-space rasterization shared by meshes and parametric surfaces.
 void projectedTriangle(Projected a,Projected b,Projected d,uint8_t g,uint16_t lit,int texture=-1,const uint16_t* palette=nullptr){
  if(saturated)return;if(++budget>TRIANGLE_LIMIT){saturated=true;return;}
  if(a.q<=0||b.q<=0||d.q<=0){++culled;return;}
  float area=(b.x-a.x)*(d.y-a.y)-(b.y-a.y)*(d.x-a.x);if(!isfinite(area)||fabsf(area)<.0001f)return;
  if(area<0){auto t=b;b=d;d=t;area=-area;}
  float xmin=lo(a.x,lo(b.x,d.x))-.5f,xmax=hi(a.x,hi(b.x,d.x))-.5f;
  float ymin=lo(a.y,lo(b.y,d.y))-.5f,ymax=hi(a.y,hi(b.y,d.y))-.5f;
  if(xmin>W-1||xmax<0||ymin>H-1||ymax<0){++culled;return;}
  int x0=ceilCell(hi(xmin,0)),x1=floorCell(lo(xmax,W-1));
  int y0=ceilCell(hi(ymin,0)),y1=floorCell(lo(ymax,H-1));
  if(x0>x1||y0>y1){++culled;return;}
  cellTests+=unsigned(x1-x0+1)*unsigned(y1-y0+1);if(cellTests>CELL_TEST_LIMIT){saturated=true;return;}++rasterized;
  float dx0=b.y-d.y,dy0=d.x-b.x,dx1=d.y-a.y,dy1=a.x-d.x,dx2=a.y-b.y,dy2=b.x-a.x;
  float w0=dx0*(x0+.5f-b.x)+dy0*(y0+.5f-b.y),w1=dx1*(x0+.5f-d.x)+dy1*(y0+.5f-d.y),w2=dx2*(x0+.5f-a.x)+dy2*(y0+.5f-a.y);
  // Sub-cell triangles are common at ASCII resolution. For a one-cell
  // bounding box, reject uncovered centers before division/interpolation.
  // Keep the same edge tests, depth, texture and budget accounting.
  if(x0==x1&&y0==y1){
   if(w0>=-.0001f&&w1>=-.0001f&&w2>=-.0001f){
    float inv=1/area,q=(w0*a.q+w1*b.q+w2*d.q)*inv;
    if(q>0){unsigned i=y0*W+x0;uint16_t z=uint16_t(q>65535.f?65535.f:q);if(z>=depth[i]){depth[i]=z;if(texture>=0&&palette){int l=texture+int(rasterNoise[i])-3;l=l<0?0:l>31?31:l;const char* ramp=".:*+x#@";live[i]={palette[l],uint8_t(ramp[l*6/31])};}else live[i]={lit,g};}}
   }return;
  }
  float inv=1/area,dq=(dx0*a.q+dx1*b.q+dx2*d.q)*inv;
  float rowQ=(w0*a.q+w1*b.q+w2*d.q)*inv,stepQ=(dy0*a.q+dy1*b.q+dy2*d.q)*inv;
  for(int y=y0;y<=y1;y++){float u=w0,v=w1,w=w2,q=rowQ;for(int x=x0;x<=x1;x++,u+=dx0,v+=dx1,w+=dx2,q+=dq)if(u>=-.0001f&&v>=-.0001f&&w>=-.0001f&&q>0){unsigned i=y*W+x;uint16_t z=uint16_t(q>65535.f?65535.f:q);if(z>=depth[i]){depth[i]=z;if(texture>=0&&palette){int l=texture+int(rasterNoise[i])-3;l=l<0?0:l>31?31:l;const char* ramp=".:*+x#@";live[i]={palette[l],uint8_t(ramp[l*6/31])};}else live[i]={lit,g};}}w0+=dy0;w1+=dy1;w2+=dy2;rowQ+=stepQ;}
 }
 void quad(Vec a,Vec b,Vec c,Vec d,uint8_t g,uint16_t col){triangle(a,b,c,g,col);triangle(a,c,d,g,col);}
 void box(Vec p,Vec s,uint8_t g,uint16_t c){if(saturated||outside(p,(fabsf(s.x)+fabsf(s.y)+fabsf(s.z))*.5f))return;Vec v[8];Projected q[8];for(int i=0;i<8;i++){v[i]=world({p.x+(i&1?1:-1)*s.x/2,p.y+(i&2?1:-1)*s.y/2,p.z+(i&4?1:-1)*s.z/2});q[i]=project(v[i]);}const uint8_t f[6][4]={{0,1,3,2},{4,6,7,5},{0,4,5,1},{2,3,7,6},{0,2,6,4},{1,5,7,3}};bool allFront=true;for(const auto& a:q)if(a.q<=0)allFront=false;
  // For this inward winding, projected negative area is front-facing. If the
  // camera is inside a box, every face is back-facing; retain original draw.
  bool front[6]{};bool anyFront=false;for(int j=0;j<6;j++){const auto& i=f[j];auto a=q[i[0]],b=q[i[1]],d=q[i[2]];front[j]=(b.x-a.x)*(d.y-a.y)-(b.y-a.y)*(d.x-a.x)<0;anyFront|=front[j];}
  for(int j=0;j<6;j++){const auto& i=f[j];if(s.x>0&&s.y>0&&s.z>0&&allFront&&anyFront&&!front[j]){culled+=2;continue;}uint16_t lit=triangleColor(v[i[0]],v[i[1]],v[i[2]],c);projectedTriangle(q[i[0]],q[i[1]],q[i[2]],g,lit);projectedTriangle(q[i[0]],q[i[2]],q[i[3]],g,lit);}}
 void frustum(Vec p,float r0,float r1,float h,int sides,uint8_t g,uint16_t c){
  if(saturated||outside({p.x,p.y+h*.5f,p.z},hi(r0,r1)+h*.5f))return;
  sides=lodSides(p,hi(r0,r1),sides,3);const auto& frustumCache=ringBank.get(sides);
  // Shared ring vertices and analytic planar side normals. The normal's
  // magnitude is constant for all angular segments, so one sqrt per object.
  Projected qb[64],qt[64];
  for(int i=0;i<sides;i++){float x=frustumCache.co[i],z=frustumCache.si[i];qb[i]=projectFast(world({p.x+r0*x,p.y,p.z+r0*z}));qt[i]=projectFast(world({p.x+r1*x,p.y+h,p.z+r1*z}));}
  auto qc=projectFast(world({p.x,p.y+h,p.z}));
  Vec localLight=lightDir;
  if(transformed&&!translationOnly&&cachedModelScale>0){float inv=1.f/cachedModelScale;localLight={(model.m[0][0]*lightDir.x+model.m[1][0]*lightDir.y+model.m[2][0]*lightDir.z)*inv,(model.m[0][1]*lightDir.x+model.m[1][1]*lightDir.y+model.m[2][1]*lightDir.z)*inv,(model.m[0][2]*lightDir.x+model.m[1][2]*lightDir.y+model.m[2][2]*lightDir.z)*inv};}
  const float d=1+frustumCache.co[1],ny=(r0-r1)*d,mag=sqrtf(2*d*h*h+ny*ny),inv=mag>0?1.f/mag:0;
  const float lx=localLight.x*h*inv,lz=localLight.z*h*inv,ly=localLight.y*ny*inv;
  const uint16_t capColor=shade(c,clamp(ambient+(1-ambient)*fabsf(localLight.y),.35f,1));
  for(int i=0;i<sides&&!saturated;i++){int n=i+1==sides?0:i+1;
   float k=mag>0?ambient+(1-ambient)*fabsf(lx*(frustumCache.co[i]+frustumCache.co[n])+lz*(frustumCache.si[i]+frustumCache.si[n])+ly):1;
   uint16_t sideColor=shade(c,clamp(k,.35f,1));
   projectedTriangle(qb[i],qb[n],qt[n],g,sideColor);
   projectedTriangle(qb[i],qt[n],qt[i],g,sideColor);
   projectedTriangle(qc,qt[i],qt[n],g,capColor);}

 }
 // A generic tapered surface of revolution, with optional scalloped profile and
 // view-dependent textured shading. Lua supplies all dimensions, material and growth.
 void lathe(Vec p,float radius,float height,float grown,int sides,int levels,float exponent,float a,int fa,float b,int fb,uint16_t c){
  if(grown<=0||radius<=0||height<=0||saturated||outside({p.x,p.y+height*grown*.5f,p.z},radius*(1+.4f*a+b)+height*grown*.5f))return;
  sides=lodSides(p,radius,sides,int(hi(12,2*hi(fa,fb)+2)));
  latheCache.ensure(sides,levels,exponent,a,fa,b,fb);latheCache.prepareView(ca,sa,ce,se);latheCache.preparePalette(c);const auto& cache=latheCache;
  Projected ring[2][64];
  bool direct=!transformed||translationOnly;Vec origin=direct?world(p):p;
  float vx0=ca*origin.x-sa*origin.z,vz0=sa*origin.x+ca*origin.z;
  int steps=ceilCell(grown*levels);
  for(int k=0;k<=steps&&!saturated;k++){
   float nominal=float(k)/levels,u=lo(nominal,grown),y=height*u;
   bool partial=nominal>grown;float shape=partial?powf(1-u,exponent):cache.profile[k];
   float r=radius*shape*smooth((height*(grown-u)+.08f)/.42f);
   auto* cur=ring[k&1];auto* prev=ring[(k+1)&1];
   if(direct){float yy=origin.y+y-center,den=distance+ce*vz0-se*yy,vy=ce*yy+se*vz0;
    for(int j=0;j<sides;j++){float zz=den+r*cache.viewZcos[j];if(zz<.4f){cur[j]={0,0,-1};continue;}float q=1.f/zz;cur[j]={screenX+fx*(vx0+r*cache.viewX[j])*q,screenY-fy*(vy+r*cache.viewZsin[j])*q,q*32768.f};}
   }else for(int j=0;j<sides;j++)cur[j]=projectFast(world({p.x+r*cache.x[j],p.y+y,p.z+r*cache.z[j]}));
   if(!k)continue;
   float skirt=partial?smooth((u-.5f/levels)/.17f):cache.skirt[k],tip=partial?1-.2f*u:cache.tip[k];float fac=(.24f+.76f*skirt)*tip;
   for(int j=0;j<sides&&!saturated;j++){int n=j+1==sides?0:j+1;auto v=prev[j],w=prev[n],x=cur[n],z=cur[j];
    if((w.x-v.x)*(x.y-v.y)-(w.y-v.y)*(x.x-v.x)>=0){++culled;continue;}
    float f=smooth((clamp(cache.illumination[j]*fac+.04f,0,1)-.12f)*1.32f);int l=int(f*31);
    projectedTriangle(v,w,x,'#',0,l,cache.palette);projectedTriangle(v,x,z,'#',0,l,cache.palette);}
  }
 }
 void radialDisc(Vec p,float radius,float amplitude,int sides,int bands,uint16_t c){
  if(radius<=0||saturated||outside(p,1.06f*radius+amplitude))return;sides=lodSides(p,radius,sides,12);discCache.ensure(sides);const auto& cache=discCache;
  Projected rings[2][64];
  for(int k=0;k<=bands&&!saturated;k++){float u=float(k)/bands,r=radius*u,h=amplitude*u*(1-u);auto* cur=rings[k&1];auto* prev=rings[(k+1)&1];
   for(int j=0;j<sides;j++)cur[j]=projectFast(world({p.x+r*cache.x[j],p.y+h*cache.height[j],p.z+r*cache.z[j]}));if(!k)continue;
   for(int j=0;j<sides&&!saturated;j++){int n=j+1==sides?0:j+1;uint16_t col=shade(c,clamp(.82f-.12f*(k-1)+cache.light[j],0,1));uint8_t g=k==bands?':':k==1?'#':'x';projectedTriangle(prev[j],cur[j],cur[n],g,col);projectedTriangle(prev[j],cur[n],prev[n],g,col);}}

 }
 void biasedPoint(Vec v,float bias,uint8_t g,uint16_t c){++points;auto p=project(world(v));if(p.q>0&&p.x>=0&&p.x<W&&p.y>=0&&p.y<H)pixel(int(p.x),int(p.y),p.q+bias,g,c);}
 void sphere(Vec p,Vec s,uint8_t g,uint16_t c,int sides=8,int bands=5,float tilt=0){
  float bound=hi(fabsf(s.x),hi(fabsf(s.y),fabsf(s.z)));if(saturated||outside(p,bound))return;sides=lodSides(p,bound,sides,6);bands=lodBands(p,hi(fabsf(s.x),fabsf(s.y)),bands);const auto& ring=ringBank.get(sides);const auto& cache=latitudeBank.get(bands);
  Projected rings[2][32];float ct=cosf(tilt),st=sinf(tilt);
  for(int i=0;i<=bands&&!saturated;i++){float cr=cache.cr[i],sr=cache.sr[i];auto* cur=rings[i&1];auto* prev=rings[(i+1)&1];
   for(int j=0;j<sides;j++){float x=s.x*cr*ring.co[j],y=s.y*sr;cur[j]=projectFast(world({p.x+x*ct-y*st,p.y+x*st+y*ct,p.z+s.z*cr*ring.si[j]}));}if(!i)continue;
   for(int j=0;j<sides&&!saturated;j++){int n=j+1==sides?0:j+1;auto v=prev[j],w=prev[n],x=cur[n],z=cur[j];if((w.x-v.x)*(x.y-v.y)-(w.y-v.y)*(x.x-v.x)>=0){++culled;continue;}float k=ambient+(1-ambient)*clamp(.5f-.4f*ring.co[j]-.3f*ring.si[j]+.3f*sr,0,1);auto col=shade(c,k);projectedTriangle(v,w,x,g,col);projectedTriangle(v,x,z,g,col);}}

 }

};
}
