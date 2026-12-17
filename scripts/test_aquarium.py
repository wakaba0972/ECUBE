"""Compile real aquarium against host stubs; simulate all events, IMU and render bounds."""
from pathlib import Path
import os,subprocess,tempfile
root=Path(__file__).resolve().parents[1];engine=root/'ECUBE_Engine'
with tempfile.TemporaryDirectory() as tmp:
 d=Path(tmp)
 (d/'Arduino.h').write_text('''#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#define PROGMEM
inline uint8_t pgm_read_byte(const uint8_t* p){return *p;}
inline long random(long a,long b){return a+std::rand()%(b-a);}
inline void delay(unsigned){}
inline uint32_t micros(){static uint32_t t=0;return t+=25000;}
struct SerialStub{void println(const char*){} template<class... T> void printf(const char*,T...){} };static SerialStub Serial;
''')
 (d/'esp_heap_caps.h').write_text('#pragma once\n')
 (d/'Wire.h').write_text('''#pragma once
#include <cstdint>
struct WireStub{bool begin(int,int,int){return true;}void setTimeOut(int){}void beginTransmission(int){}void write(uint8_t){}int endTransmission(bool=true){return 0;}int requestFrom(uint8_t,uint8_t n){return n;}int read(){return 0;}};static WireStub Wire;
''')
 # Test-only exposure of private fields through class -> struct; actual production methods unchanged.
 (d/'AquariumTestSource.h').write_text((engine/'Aquarium.cpp').read_text().replace('class Aquarium final:public Animation {','struct Aquarium final:public Animation {'))
 (d/'test.cpp').write_text(r'''
#include "AquariumTestSource.h"
#include <array>
#include <cassert>
#include <algorithm>
using Frame=std::array<uint16_t,240*240>;
Frame draw(Aquarium& a){Frame f{};for(int y=0;y<240;y+=16){std::array<uint16_t,240*16+2> b{};b.front()=1234;b.back()=5678;a.renderStrip(b.data()+1,y);assert(b.front()==1234&&b.back()==5678);std::copy(b.begin()+1,b.end()-1,f.begin()+240*y);}return f;}
int main(){Aquarium a;assert(a.begin());auto initial=draw(a);a.update(.1f);assert(draw(a)==initial);a.snapshot();assert(draw(a)!=initial);
 for(int ev=0;ev<Aquarium::EventCount;++ev){for(auto& tm:a.eventTimers)tm=5000;a.event=-1;a.eventTimers[ev]=0;a.update(.1f);assert(a.event==ev);a.snapshot();draw(a);for(int i=0;i<230;++i){a.update(.1f);assert(a.liveCount<MAX_GLYPHS);if(i%20==0){a.snapshot();draw(a);}}assert(a.event==-1);}
 assert(Aquarium::EventCount==4);
 a.event=Aquarium::Jelly;
 for(float t:{0.f,17.f}){a.eventAge=t;a.liveCount=0;a.drawEvent();for(int i=0;i<a.liveCount;++i){auto g=a.live[i];assert(t==0?g.x+g.w<0:g.x>=240);}}
 a.eventAge=7.75f;a.liveCount=0;a.drawEvent();assert(a.liveCount==12);auto bell=a.live[8];assert(bell.c=='(');int span=a.live[11].x-a.live[9].x;for(int j=0;j<8;++j)assert(a.live[j].c=='('||a.live[j].c==')');for(int j=9;j<12;++j)assert(a.live[j].c=='~');a.eventAge+=.775f;a.liveCount=0;a.drawEvent();assert(a.liveCount==12);assert(a.live[11].x-a.live[9].x>span);assert(a.live[8].w<bell.w);assert(a.live[8].h>bell.h);
 a.event=Aquarium::Vent;a.seedVent();a.eventAge=0;a.liveCount=0;a.drawEvent();assert(a.liveCount==1);a.eventAge=1;a.liveCount=0;a.drawEvent();assert(a.liveCount==3);a.eventAge=17.9f;a.liveCount=0;a.drawEvent();assert(a.liveCount==0);
 a.event=Aquarium::School;a.eventAge=11.99f;a.liveCount=0;a.drawEvent();for(int i=0;i<a.liveCount;++i)assert(a.live[i].x>=240);a.event=-1;
 a.glowTimer=0;a.update(.1f);assert(a.glowLeft>0);for(int i=0;i<50;++i)a.update(.1f);assert(a.glow>.9f);a.snapshot();draw(a);
 for(int m=1;m<=2;++m){a.mutation=m;a.mutationLeft=50;a.update(.1f);a.snapshot();draw(a);assert(a.mutation==m);}
 a.mutationLeft=.01f;a.update(.1f);assert(a.mutation==0);
 a.shake=0;a.shrinking=false;a.unconscious=false;a.mutation=0;a.scale=BASE_SCALE;
 // Each reaction is emitted once, remains at its original location, rotates and fades.
 for(int dir:{-1,1})for(float theta:{0.f,.7f,-1.2f,2.8f})for(int k=0;k<2;++k){
  a.dir=dir;a.angle=theta;a.cs=cosf(theta);a.sn=sinf(theta);a.x=120;a.y=110;a.previousMood=Aquarium::Calm;
  a.mood=k?Aquarium::Happy:Aquarium::Scared;a.updateMoodText(0);float cx=a.moodText.x,cy=a.moodText.y;
  a.x+=30;a.y+=20;a.dir=-dir;a.liveCount=0;a.updateMoodText(.2f);a.drawMood();assert(a.liveCount==(k?2:1));
  assert(a.moodText.x==cx&&a.moodText.y==cy);
  for(int j=0;j<a.liveCount;++j){auto g=a.live[j];float sx,sy;a.screen(cx+1.5f*sinf(.6f)+(k?(j?4:-4):0),cy-2.4f,sx,sy);assert(fabsf(g.x+g.w*.5f-sx)<=.51f);assert(fabsf(g.y+g.h*.5f-sy)<=.51f);assert(fabsf(g.angle-theta)<.001f);}
  auto bright=a.live[0].color;a.updateMoodText(1.f);a.liveCount=0;a.drawMood();assert(a.live[0].color<bright);a.updateMoodText(.3f);a.liveCount=0;a.drawMood();assert(a.liveCount==0);
 }
 // The same rebase as floating words preserves anchor on gravity rotation.
 a.angle=0;a.cs=1;a.sn=0;a.previousMood=Aquarium::Calm;a.mood=Aquarium::Scared;a.updateMoodText(0);float sx,sy;a.screen(a.moodText.x,a.moodText.y,sx,sy);
 imuOK=referenced=true;fused[selectedAxis]=.7f;a.updateGravity(0,true);float rx,ry;a.screen(a.moodText.x,a.moodText.y,rx,ry);assert(fabsf(rx-sx)<.001f&&fabsf(ry-sy)<.001f);a.liveCount=0;a.drawMood();assert(fabsf(a.live[0].angle-a.angle)<.001f);imuOK=referenced=false;fused[selectedAxis]=0;
 a.text.word=nullptr;a.angle=0;a.cs=1;a.sn=0;a.liveCount=0;a.atmosphere();for(int i=0;i<a.liveCount;++i)assert(a.live[i].c!='/');
 a.fear=2;a.update(.1f);assert(a.mood==Aquarium::Scared);a.fear=0;a.joy=2;a.update(.1f);assert(a.mood==Aquarium::Happy);a.joy=0;a.curiosity=2;a.update(.1f);assert(a.mood==Aquarium::Curious);a.curiosity=0;a.hunger=0;a.fatigue=1;a.update(.1f);assert(a.mood==Aquarium::Sleepy);
 imuOK=referenced=true;lastGyro[0]=160; a.update(.1f);assert(fabsf(a.currentX)>0);lastGyro[0]=0;for(int i=0;i<60;++i)a.update(.1f);assert(fabsf(a.currentX)<.01f);
 for(int i=0;i<3;++i)a.plantLife[i]=0;a.update(.1f);for(auto& l:a.leaves)assert(l.active);
 for(int i=0;i<18000;++i){a.update(.1f);assert(a.liveCount<MAX_GLYPHS);assert(std::isfinite(a.x)&&std::isfinite(a.y));if(i%300==0){a.snapshot();draw(a);}}
 puts("Aquarium: all events, glow, moods, mutations, flow, plants, 30 min simulation, strip bounds and snapshot passed");}
''')
 flags=['-std=c++11','-O1','-g']
 if os.environ.get('ECUBE_SANITIZE')=='1':flags+=['-fsanitize=address,undefined','-fno-omit-frame-pointer','-no-pie']
 subprocess.run(['g++',*flags,'-I',str(d),'-I',str(engine),str(d/'test.cpp'),'-o',str(d/'test')],check=True)
 subprocess.run([str(d/'test')],check=True)
