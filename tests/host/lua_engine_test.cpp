#include "Animation.h"
#include "LuaAnimation.h"
#include "LuaScene.h"
#include "SPIFFS.h"
#include <cassert>
#include <cstdio>
#include <chrono>
#include <fstream>
#include <sstream>
FS SPIFFS;
int64_t mockTimerAdvance=0,mockTimerOffset=0;
extern bool mockRemoteEnabled;extern const char* mockRemoteSource;extern const char* mockPreviousSource;
static unsigned lit(Animation& a){unsigned n=0;uint16_t pix[240*16];for(int y=0;y<240;y+=16){a.renderStrip(pix,y);for(auto c:pix)n+=c!=0;}return n;}
static uint32_t hashFrame(Animation& a){uint32_t h=2166136261u;uint16_t pix[240*16];for(int y=0;y<240;y+=16){a.renderStrip(pix,y);for(auto c:pix)h=(h^c)*16777619u;}return h;}
static void checkFallback(const char* code,bool runtime){assert(luaWriteOverride(0,String(code)));auto* a=makeRain();assert(a&&a->begin());if(runtime)a->update(.033f);for(int i=0;i<60;i++)a->update(.033f);a->snapshot();assert(lit(*a)>100);delete a;assert(luaRemoveOverride(0));}
int main(int argc,char** argv){setvbuf(stdout,nullptr,_IONBF,0);
 // Force a truly offline boot on the first pass. No storage format is needed.
 SPIFFS.available=false;
 Animation*(*fs[])()={makeRain,makeAquarium,makeChristmas,makeSnowGlobe,makeSantaSleigh};
 for(int k=0;k<5;k++){auto* a=fs[k]();assert(a&&a->begin());auto start=std::chrono::steady_clock::now();unsigned n=0;int total=k==1?18000:1800;for(int f=0;f<total;f++){luaEngineSetTilt(k==1?25*sinf(f*.01f):0);a->update(1.f/30);a->snapshot();assert(a->frameReady()&&a->healthy());if(f%30==0){n=lit(*a);if(f>300)assert(n>20);}}auto p=luaLastRenderStats();printf("BUILTIN %d: %d frames, last lit=%u, host time %.2fs, calls=%u tris=%u peakVM=%u dropped=%u\n",k,total,n,std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count(),p.calls,p.triangles,(unsigned)p.peakVM,p.dropped);assert(p.dropped==0);if(k==2||k==3||k==4)assert(p.calls<200);delete a;}
 SPIFFS.available=true;
 // Model/depth math and snapshot publication.
 {ecube::Raster r;r.clear();r.pixel(40,30,10,'#',0xf800);r.pixel(40,30,5,'@',0x07e0);assert(r.live[30*80+40].color==0xf800);r.snapshot();r.pixel(40,30,20,'@',0x07e0);assert(r.view[30*80+40].color==0xf800);auto m=ecube::Matrix::trs({2,3,4},{0,0,0},2);auto p=m.apply({1,2,3});assert(p.x==4&&p.y==7&&p.z==10);}
 // Test all major bindings and native scene graph/particles with a custom script.
 const char* custom=R"LUA(local t,n,e=0,0,0
function init()
 assert(io==nil and os==nil and debug==nil and load==nil and pcall==nil)
 n=engine.node(1,0,2,2,2,'#',255,40,40,8)
 e=engine.emitter(20,0,2,0,0,-1,0,2,1,2,3,'*',255,255,255)
 assert(engine.capsule_hit(0,0,10,0,5,1,2,2,0))
 assert(engine.noise(1,2,3)>=0)
end
function update(dt)
 t=t+dt;engine.camera(0,.12,8,340,0);engine.light(1,2,3,.7)
 engine.transform(n,0,0,0,t,t,0,1);engine.draw_scene();engine.particles(e,dt,1)
 engine.rect(3,3,5,2,9000,'#',20,255,30)
 engine.glyph(20,20,10,14,'A',255,255,255,true,0)
end)LUA";
 assert(luaWriteOverride(0,String(custom)));String text;assert(luaReadOverride(0,text)&&text==custom);assert(!luaWriteOverride(-1,"bad"));assert(!luaWriteOverride(0,String(std::string(8193,'x'))));
 auto* a=makeRain();assert(a&&a->begin());a->snapshot();auto h=hashFrame(*a);a->update(.1f);assert(hashFrame(*a)==h);a->snapshot();assert(hashFrame(*a)!=h);delete a;assert(luaRemoveOverride(0));
 checkFallback("function init( broken",false);
 checkFallback("function init() end\nfunction update(dt) if dt>0 then while true do end end end",true);
 checkFallback("function init() local t={} for i=1,100000 do t[i]={i,i,i} end end\nfunction update(dt) end",false);
 checkFallback("function init() end\nfunction update(dt) if dt>0 then error(123) end end",true);
 // Save a good override, then a delayed-failing one. The old version must
 // survive both runtime fallback and a new scene instance.
 const char* goodOverride="function init() end function update(dt) engine.pixel(40,30,1,'@',255,255,255) end";
 const char* badOverride="local n=0 function init() end function update(dt) n=n+1 if n>12 then error('delayed') end end";
 assert(luaValidateSource(goodOverride)&&luaValidateSource(badOverride));
 assert(!luaValidateSource("local n=0 function init() end function update(dt) n=n+1 if n==5 then error('smoke') end end"));
 assert(luaWriteOverride(0,goodOverride)&&luaWriteOverride(0,badOverride));a=makeRain();assert(a&&a->begin());for(int i=0;i<20;i++){a->update(.033f);a->snapshot();assert(a->healthy());}assert(lit(*a)>0);delete a;
 assert(luaReadOverride(0,text)&&text==goodOverride);assert(SPIFFS.files.count("/rain.lua.bad"));a=makeRain();assert(a&&a->begin());a->snapshot();assert(lit(*a)>0);delete a;assert(luaRemoveOverride(0));assert(!SPIFFS.files.count("/rain.lua.bad"));
 // An interrupted override commit retains at least one readable version.
 assert(luaWriteOverride(0,goodOverride));SPIFFS.renameBudget=1;assert(!luaWriteOverride(0,badOverride));SPIFFS.renameBudget=-1;assert(luaReadOverride(0,text)&&text==goodOverride);assert(luaRemoveOverride(0));
 // Retained geometry and hierarchy propagation.
 {ecube::SceneGraph graph;ecube::Raster r;int root=graph.add(ecube::SceneGraph::GROUP,0,{0,0,0},' ',0,3),child=graph.add(ecube::SceneGraph::BOX,root,{1,1,1},'#',0xffff,3);graph.draw(r);assert(graph.matrices[child-1].m[0][3]==0);graph.get(root)->position.x=3;graph.markDirty(root);graph.draw(r);assert(graph.matrices[child-1].m[0][3]==3);graph.get(root)->visible=false;graph.markDirty(root);graph.draw(r);assert(!graph.visible[child-1]);}
 const char* geometry=R"LUA(local mesh,cloud,t=0,0,0
function init()
 mesh=engine.indexed_new(3,1)
 engine.indexed_vertex(mesh,1,-1,-1,0);engine.indexed_vertex(mesh,2,1,-1,0);engine.indexed_vertex(mesh,3,0,1,0)
 engine.indexed_face(mesh,1,1,2,3,'#',255,255,255,false)
 cloud=engine.cloud_new(2)
 engine.cloud_set(cloud,1,0,0,-1,0,'@',255,0,0,0)
 engine.cloud_set(cloud,2,1,0,-1,1,'*',0,255,0)
end
function update(dt)
 t=t+dt;engine.camera(0,0,8,340,0);engine.indexed_draw(mesh,t,0,0,1,1,1);engine.cloud_draw(cloud,1,1,1,1,4,t,.2,.8,3)
end)LUA";
 assert(luaWriteOverride(0,String(geometry)));a=makeRain();assert(a&&a->begin());a->snapshot();assert(lit(*a)>0);h=hashFrame(*a);
 mockTimerAdvance=40000;a->update(.033f);a->snapshot();mockTimerAdvance=0;assert(a->healthy()&&!a->frameReady()&&hashFrame(*a)==h);assert(luaLastRenderStats().dropped==1);
 a->update(.033f);a->snapshot();assert(a->healthy()&&a->frameReady());delete a;assert(luaRemoveOverride(0));
 const char* heavy="function init() end function update(dt) engine.pixel(40,30,1,'@',255,255,255) if dt>0 then for i=1,80 do engine.rect(0,0,80,60,2,'#',255,255,255) end end end";
 assert(luaWriteOverride(0,String(heavy)));a=makeRain();assert(a&&a->begin());a->snapshot();h=hashFrame(*a);
 for(int i=0;i<3;i++){a->update(.033f);a->snapshot();assert(a->healthy()&&!a->frameReady()&&hashFrame(*a)==h);}
 a->update(.033f);a->snapshot();assert(a->healthy()&&a->frameReady());delete a;assert(luaRemoveOverride(0));
 assert(!luaValidateSource("function init() local m=engine.indexed_new(3,1);engine.indexed_face(m,1,1,2,4,'#',255,0,0) end function update(dt) end"));
 assert(!luaValidateSource("function init() local c=engine.cloud_new(2);engine.cloud_set(c,3,0,0,0,0,'*',255,255,255) end function update(dt) end"));
 // API 4: retained group records local geometry and composes transforms.
 const char* direct=R"LUA(function init() end
function update(dt) engine.camera(0,0,8,340,0);engine.light(1,2,3,.7);engine.model(1,.2,0,0,0,0,1);engine.box(0,0,0,1,1,1,'#',120,160,220);engine.line(-1,0,0,1,0,0,'+',255,255,255);engine.reset_model() end)LUA";
 const char* retained=R"LUA(local g
function init() g=engine.group_record(2,function() engine.box(0,0,0,1,1,1,'#',120,160,220);engine.line(-1,0,0,1,0,0,'+',255,255,255) end) end
function update(dt) engine.camera(0,0,8,340,0);engine.light(1,2,3,.7);engine.group_draw(g,1,.2,0,0,0,0,1) end)LUA";
 assert(luaWriteOverride(0,String(direct)));a=makeRain();assert(a&&a->begin());a->snapshot();h=hashFrame(*a);delete a;
 assert(luaWriteOverride(0,String(retained)));a=makeRain();assert(a&&a->begin());a->snapshot();assert(hashFrame(*a)==h&&luaLastRenderStats().retainedOps==2);delete a;assert(luaRemoveOverride(0));
 assert(!luaValidateSource("function init() engine.group_record(1,function() engine.point(0,0,0,'*',255,255,255);engine.point(0,0,0,'*',255,255,255) end) end function update(dt) end"));
 assert(!luaValidateSource("function init() engine.group_record(1,function() engine.pixel(1,1,1,'*',255,255,255) end) end function update(dt) end"));
 assert(!luaValidateSource("function init() engine.group_record(1,function() engine.group_record(1,function() end) end) end function update(dt) end"));
 // Unrelated scripts use shared assets, batch transforms and parent propagation.
 const char* hierarchy=R"LUA(local parent,child
function init()
 local g=engine.group_record(2,function() engine.box(0,0,0,1,1,1,'#',120,160,220);engine.line(-1,0,0,1,0,0,'+',255,255,255) end)
 parent=engine.node(0,0,0,0,0,' ',0,0,0,3);child=engine.node_group(parent,g)
 engine.transform(parent,1,0,0,0,0,0,1);engine.transform(child,0,.2,0,0,0,0,1)
end
function update(dt)
 engine.camera(0,0,8,340,0);engine.light(1,2,3,.7);engine.visible(parent,dt==0);engine.draw_scene()
end)LUA";
 const char* instanced=R"LUA(local g,b
function init()
 g=engine.group_record(2,function() engine.box(0,0,0,1,1,1,'#',120,160,220);engine.line(-1,0,0,1,0,0,'+',255,255,255) end)
 b=engine.buffer(14);b[1]=1;b[2]=.2;b[7]=1 -- second instance has zero scale
end
function update(dt) engine.camera(0,0,8,340,0);engine.light(1,2,3,.7);engine.group_instances(g,b,2) end)LUA";
 assert(luaWriteOverride(0,String(hierarchy)));a=makeRain();assert(a&&a->begin());a->snapshot();assert(hashFrame(*a)==h&&luaLastRenderStats().retainedOps==2);for(int i=0;i<200;i++){a->update(0);a->snapshot();assert(a->healthy()&&hashFrame(*a)==h);}a->update(.033f);a->snapshot();assert(a->healthy()&&lit(*a)==0);delete a;
 assert(luaWriteOverride(0,String(instanced)));a=makeRain();assert(a&&a->begin());a->snapshot();assert(hashFrame(*a)==h&&luaLastRenderStats().retainedOps==2);delete a;assert(luaRemoveOverride(0));
 assert(!luaValidateSource("function init() end function update(dt) engine.group_record(1,function() end) end"));
 assert(!luaValidateSource("function init() local g=engine.group_record(1,function() end);local b=engine.buffer(6);engine.group_instances(g,b,1) end function update(dt) end"));
 assert(!luaValidateSource("function init() local g=engine.group_record(1,function() end);local b=engine.buffer(7);b[7]=11;engine.group_instances(g,b,1) end function update(dt) end"));
 assert(luaValidateSource("local n function init() n=engine.node(1,0,1,1,1,'#',255,0,0,3) end function update(dt) engine.node_material(n,'@',0,255,0);engine.draw_scene() end"));
 puts("Generic API4 hierarchy assets, batch instancing, frame equivalence, visibility, material and validation passed");
 const char* batches=R"LUA(local stamp,field,fall,path,mesh,pal
function init()
 stamp=engine.stamp_new(2);engine.stamp_set(stamp,1,0,0,5,4,100,'#',255,200,50);engine.stamp_set(stamp,2,2,2,1,1,110,'@',255,255,255)
 field=engine.screen_field_new(1);engine.screen_field_set(field,1,1,10,-2,1,.5,120,'*',255,255,255,.7)
 fall=engine.buffer(5);fall[1]=0;fall[2]=0;fall[3]=.8;fall[4]=.5;fall[5]=2
 path=engine.buffer(9);path[1]=-1;path[4]=0;path[7]=1
 mesh=engine.indexed_new(3,1);engine.indexed_vertex(mesh,1,-1,-1,0);engine.indexed_vertex(mesh,2,1,-1,0);engine.indexed_vertex(mesh,3,0,1,0);engine.indexed_face(mesh,1,1,2,3,'#',0,0,0,false,1);pal=engine.buffer(1);pal[1]=65535
end
function update(dt)
 engine.camera(0,0,8,340,0);engine.stamp_draw(stamp,10,10);engine.heightfield(3,42,30,4,1,.2,0,0,0,20,2,'.',50,70,90,'*',120,160,220,false,'*',0,0,0);engine.screen_field_draw(field,dt,1,1,.1,1);engine.fall_draw(fall,1,dt,-1,1,1,'.','*',255,255,255);engine.path_tail(path,3,2,3,0,'+*#@',.2,.5,.8,255,175,12,0,45,48,1,1,2,.5);engine.indexed_draw(mesh,0,0,-1,1,1,1,pal)
end)LUA";
 assert(luaValidateSource(String(batches)));assert(luaWriteOverride(0,String(batches)));a=makeRain();assert(a&&a->begin());a->update(.033f);a->snapshot();assert(a->healthy()&&a->frameReady()&&lit(*a)>100);delete a;assert(luaRemoveOverride(0));
 assert(!luaValidateSource("function init() local s=engine.stamp_new(1);engine.stamp_set(s,2,0,0,1,1,1,'*',0,0,0) end function update(dt) end"));
 assert(!luaValidateSource("function init() local b=engine.buffer(4);engine.fall_draw(b,1,0,-1,1,1,'.','*',255,255,255) end function update(dt) end"));
 assert(!luaValidateSource("function init() local b=engine.buffer(3);engine.path_tail(b,2,1,1,0,'+*#@',.2,.5,.8,255,175,12,0,45,48,1,1,2,.5) end function update(dt) end"));
 puts("API4 retained groups, capacity/unsupported operation rejection, stamps, particle fields, path and indexed palette passed");
 mockRemoteEnabled=true;mockRemoteSource="function init() end function update(dt) engine.pixel(40,30,1,'@',255,255,255) end";mockPreviousSource=nullptr;
 assert(luaSceneFind("galaxy")==6&&luaSceneValid(6)&&!luaSceneValid(5));auto* dynamic=makeLuaScene(6);assert(dynamic&&dynamic->begin());dynamic->snapshot();assert(lit(*dynamic)>0);delete dynamic;
 mockPreviousSource=mockRemoteSource;mockRemoteSource="function init() end function update(dt) if dt>0 then error('bad current') end end";dynamic=makeLuaScene(6);assert(dynamic&&dynamic->begin());dynamic->update(.033f);dynamic->snapshot();assert(lit(*dynamic)>0);delete dynamic;
 mockPreviousSource=nullptr;dynamic=makeLuaScene(6);assert(dynamic&&dynamic->begin());dynamic->snapshot();h=hashFrame(*dynamic);dynamic->update(.033f);dynamic->snapshot();assert(!dynamic->healthy()&&!dynamic->frameReady()&&hashFrame(*dynamic)==h);delete dynamic;
 mockRemoteEnabled=false;assert(!luaSceneValid(6)&&!makeLuaScene(6));
 assert(!luaValidateSource("function init() local b=engine.buffer(8); b[9]=1 end function update(dt) end"));
 assert(luaValidateSource("local b function init() b=engine.buffer(8);b[8]=.25 end function update(dt) assert(b[8]==.25) end"));
 for(int i=1;i<argc;i++){std::ifstream f(argv[i],std::ios::binary);assert(f);std::ostringstream body;body<<f.rdbuf();assert(luaValidateSource(String(body.str())));printf("Validated script: %s\n",argv[i]);}
 printf("Lua engine host integration: built-ins, offline boot, storage overrides, native API, snapshot, invalid script, timeout and memory-limit fallback passed\n");
}
