#include <cassert>
#include <cstdio>
#include <random>
#include "LuaRender.h"
#define ecube old_ecube
#include "raster_before/LuaRender.h"
#undef ecube
int main(){ecube::Raster a;old_ecube::Raster b;std::mt19937 rng(1234);std::uniform_real_distribution<float> x(-3,83),y(-3,63),d(-12,12),q(200,65000);uint16_t pal[32];for(int k=0;k<32;k++)pal[k]=k*2047;for(int i=0;i<20000;i++){if(i%40==0){a.clear();b.clear();}float px=x(rng),py=y(rng),s=(i%3==0?.06f:1.f);ecube::Projected v[3]={{px,py,q(rng)},{px+s*d(rng),py+s*d(rng),q(rng)},{px+s*d(rng),py+s*d(rng),q(rng)}};int tex=i%2?i%32:-1;a.projectedTriangle(v[0],v[1],v[2],'#',12345,tex,pal);b.projectedTriangle({v[0].x,v[0].y,v[0].q},{v[1].x,v[1].y,v[1].q},{v[2].x,v[2].y,v[2].q},'#',12345,tex,pal);assert(a.budget==b.budget&&a.cellTests==b.cellTests&&a.rasterized==b.rasterized&&a.culled==b.culled&&a.saturated==b.saturated);for(int k=0;k<ecube::N;k++)assert(a.depth[k]==b.depth[k]&&a.live[k].color==b.live[k].color&&a.live[k].glyph==b.live[k].glyph);}puts("20,000 triangles: exact cell/depth/counter equivalence");}
