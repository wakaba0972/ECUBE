#pragma once
#include "LuaRender.h"
#include <new>
namespace ecube {
// Parent IDs always refer to earlier nodes; no cycles, stable handles, no per-frame allocation.
class SceneGraph {
 public:
 enum Kind {GROUP,BOX,SPHERE,FRUSTUM,ASSET};
 static constexpr int MAX_NODES=96;
 struct Node {Kind kind;int parent;Vec dimensions,position,rotation;float scale;bool visible;uint8_t glyph,sides;uint16_t color;const void* asset;};
 Node nodes[MAX_NODES];Matrix matrices[MAX_NODES];bool visible[MAX_NODES];bool changed[MAX_NODES]{},dirty[MAX_NODES]{};int count=0;
 int add(Kind kind,int parent,Vec dims,uint8_t g,uint16_t c,int sides){if(count>=MAX_NODES||parent<0||parent>count)return 0;nodes[count]={kind,parent,dims,{0,0,0},{0,0,0},1,true,g,uint8_t(sides),c,nullptr};dirty[count]=true;return ++count;}
 Node* get(int id){return id>0&&id<=count?&nodes[id-1]:nullptr;}
 void markDirty(int id){if(id>0&&id<=count)dirty[id-1]=true;}
 template<class DrawAsset> void draw(Raster& r,DrawAsset drawAsset){for(int i=0;i<count&&!r.saturated;i++){const auto& n=nodes[i];bool recalc=dirty[i]||(n.parent&&changed[n.parent-1]);changed[i]=recalc;dirty[i]=false;if(recalc){Matrix m=Matrix::trs(n.position,n.rotation,n.scale);bool show=n.visible&&n.scale>0;if(n.parent){m=matrices[n.parent-1]*m;show=show&&visible[n.parent-1];}if(!m.valid()){m=Matrix::identity();show=false;}matrices[i]=m;visible[i]=show;}if(!visible[i]||n.kind==GROUP)continue;r.setModel(matrices[i]);switch(n.kind){case BOX:r.box({0,0,0},n.dimensions,n.glyph,n.color);break;case SPHERE:r.sphere({0,0,0},n.dimensions,n.glyph,n.color);break;case FRUSTUM:r.frustum({0,0,0},n.dimensions.x,n.dimensions.y,n.dimensions.z,n.sides,n.glyph,n.color);break;case ASSET:if(!drawAsset(n.asset)){for(int j=0;j<count;j++)dirty[j]=true;r.resetModel();return;}break;default:break;}}if(r.saturated)for(int i=0;i<count;i++)dirty[i]=true;r.resetModel();}
 void draw(Raster& r){draw(r,[](const void*){return true;});}
};
// Native emitter: state and updates stay on the simulation core. Lua sets the parameters.
class Emitter {
 struct Particle{Vec pos;float remaining;};
 Particle* p=nullptr;uint32_t state=0x9e3779b9u;
 float random(){state^=state<<13;state^=state>>17;state^=state<<5;return float(state&65535u)/65535.f;}
 void reset(Particle& a,bool initial){a.remaining=initial?random()*life:life;a.pos={origin.x+(random()-.5f)*spread.x,origin.y+(random()-.5f)*spread.y,origin.z+(random()-.5f)*spread.z};if(initial){float elapsed=life-a.remaining;a.pos.x+=velocity.x*elapsed;a.pos.y+=velocity.y*elapsed;a.pos.z+=velocity.z*elapsed;}}
 public:
 int count=0;Vec origin{},velocity{},spread{};float life=1;uint8_t glyph='*';uint16_t color=0xffff;
 Emitter()=default;~Emitter(){delete[] p;}Emitter(const Emitter&)=delete;Emitter& operator=(const Emitter&)=delete;
 bool begin(int n,Vec o,Vec v,Vec s,float l,uint8_t g,uint16_t c,uint32_t seed){count=n;origin=o;velocity=v;spread=s;life=l;glyph=g;color=c;state=seed?seed:1;p=new(std::nothrow) Particle[n];if(!p)return false;for(int i=0;i<n;i++)reset(p[i],true);return true;}
 void draw(Raster& r,float dt,float fraction){int shown=int(count*fraction);for(int i=0;i<count;i++){auto& a=p[i];a.remaining-=dt;if(a.remaining<=0)reset(a,false);a.pos.x+=velocity.x*dt;a.pos.y+=velocity.y*dt;a.pos.z+=velocity.z*dt;if(i<shown)r.point(a.pos,glyph,color);}}
};
inline uint32_t noiseHash(uint32_t n){n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;n^=n>>16;return n;}
inline float noise(float x,float y,float z){int ix=int(floorf(x)),iy=int(floorf(y)),iz=int(floorf(z));float u=x-ix,v=y-iy,w=z-iz;u=u*u*(3-2*u);v=v*v*(3-2*v);w=w*w*(3-2*w);float a=0;for(int k=0;k<2;k++)for(int j=0;j<2;j++)for(int i=0;i<2;i++){uint32_t n=uint32_t(ix+i)*73856093u^uint32_t(iy+j)*19349663u^uint32_t(iz+k)*83492791u;float f=(noiseHash(n)&65535u)/65535.f;a+=f*(i?u:1-u)*(j?v:1-v)*(k?w:1-w);}return a;}
}
