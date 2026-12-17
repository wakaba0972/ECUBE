"""Compile the real strip renderer with tiny Arduino stubs; check all covers and zooms.
Does not test SPI/DMA, ESP32 timing, or physical optical mirroring."""
from pathlib import Path
import os, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
engine=root/'ECUBE_Engine'
with tempfile.TemporaryDirectory() as d:
    d=Path(d)
    (d/'Arduino.h').write_text('''#pragma once
#include <cstdint>
#include <algorithm>
using std::min; using std::max;
#define PROGMEM
inline uint8_t pgm_read_byte(const uint8_t* p){return *p;}
''')
    (d/'esp_heap_caps.h').write_text('#pragma once\n')
    (d/'test.cpp').write_text(r'''
#include "CoverFlow.h"
#include "OtaVerifyScreen.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <algorithm>
#include <cstdint>
int slots[9]={0,8,1,5,2,3,4,6,7};
int settingsFirstApp(){return 0;}
int settingsNext(int current,int delta){int i=0;while(i<9&&slots[i]!=current)++i;assert(i<9);return slots[(i+(delta<0?8:1))%9];}
using Frame=std::array<uint16_t,240*240>;
Frame draw(CoverFlow& c){
 Frame f{};
 for(int y=0;y<LCD_H;y+=STRIP){
  std::array<uint16_t,LCD_W*STRIP+2> strip{};strip.front()=0x1234;strip.back()=0x9876;
  c.renderStrip(strip.data()+1,y);
  assert(strip.front()==0x1234&&strip.back()==0x9876);
  std::copy(strip.begin()+1,strip.end()-1,f.begin()+y*LCD_W);
 }
 assert(std::count_if(f.begin(),f.end(),[](uint16_t x){return x!=0;})>1000);
 return f;
}
// At card mid-height, each visible card must have a black gutter.
void checkGutters(const Frame& f){
 int last=-1,runs=0;bool in=false;
 for(int x=0;x<240;++x){bool filled=f[103*240+x]!=0;
  if(filled&&!in){if(last>=0)assert(x-last-1>=8);++runs;}
  if(filled)last=x;
  in=filled;
 }
 assert(runs>=2);
}
struct TestScene:Animation {
 int calls=0;
 bool begin() override{return true;}
 void update(float) override{}
 void snapshot() override{}
 void renderStrip(uint16_t* out,int y) override{assert(y==calls%15*16);++calls;std::fill(out,out+LCD_W*STRIP,0xf81f);}
};
void verifyScreen(){
 TestScene a;
 auto frame=[&](uint32_t ms,uint32_t n){OtaVerifyScreen ui(a,ms,n);Frame f{};
 for(int y=0;y<LCD_H;y+=STRIP){std::array<uint16_t,LCD_W*STRIP+2> b{};b.front()=0x1234;b.back()=0x9876;ui.renderStrip(b.data()+1,y);assert(b.front()==0x1234&&b.back()==0x9876);std::copy(b.begin()+1,b.end()-1,f.begin()+y*LCD_W);}
 assert(std::find(f.begin(),f.end(),0xf81f)==f.end());return f;};
 Frame first=frame(0,0),half=frame(5000,60),end=frame(10000,60);
 assert(a.calls==45&&first!=half&&half!=end);
 assert(first[135*240+239-26]!=rgb(100,255,150));
 assert(half[135*240+239-26]==rgb(100,255,150));
 assert(half[135*240+239-150]!=rgb(100,255,150));
 assert(end[135*240+239-150]==rgb(100,255,150));
 puts("OTA verification: strip bounds, background render calls, masking and progress passed");
}
int main(){verifyScreen();
 CoverFlow c;assert(c.begin());
 for(int reorder=0;reorder<2;++reorder){
  for(int id=0;id<9;++id){
   c.choose(id,0);Frame base=draw(c);assert(base==draw(c));assert(!c.moving());checkGutters(base);
   for(int delta:{-1,1}){
    c.choose(id,delta);assert(c.moving());assert(base!=draw(c));
    for(int i=0;i<60;++i){c.update(.016f);checkGutters(draw(c));}
    assert(!c.moving()&&base==draw(c));
   }
   for(int j=1;j<=12;++j){c.setZoom(j/12.f);assert(base!=draw(c));}
   c.setZoom(0);assert(base==draw(c));
   c.setZoom(1.5f);Frame full=draw(c);c.setZoom(1);assert(full==draw(c));
   c.setZoom(-1);assert(base==draw(c));
  }
  std::reverse(slots,slots+9);
 }
 Animation* cat=makeGiftDog();assert(cat&&cat->begin());
 cat->snapshot();
 auto catFrame=[&](){Frame f{};for(int y=0;y<LCD_H;y+=STRIP){std::array<uint16_t,LCD_W*STRIP+2> strip{};strip.front()=0x1234;strip.back()=0x9876;cat->renderStrip(strip.data()+1,y);assert(strip.front()==0x1234&&strip.back()==0x9876);std::copy(strip.begin()+1,strip.end()-1,f.begin()+y*LCD_W);}return f;};
 Frame previous=catFrame();int changed=0;
 for(int i=0;i<160;++i){cat->update(.1f);assert(catFrame()==previous);cat->snapshot();Frame next=catFrame();if(next!=previous)++changed;previous=next;}
 assert(changed>100);
 auto pink=[](const Frame& f){return std::count_if(f.begin(),f.end(),[](uint16_t c){return (c>>11)>10&&(c&31)>6&&int(c>>11)*2>int((c>>5)&63)+8;});};
 // Compare petting with an identical unpetted animation at the same time.
 Animation* control=makeGiftDog();assert(control&&control->begin());
 for(int i=0;i<160;++i)control->update(.1f);
 auto petFrame=catFrame; // snapshot must not change until published
 cat->pet();assert(petFrame()==previous);
 for(int i=0;i<6;++i){cat->update(.1f);control->update(.1f);}
 cat->snapshot();Frame burst=catFrame();
 Animation* saved=cat;cat=control;cat->snapshot();Frame idle=catFrame();cat=saved;
 assert(burst!=idle); // hand and pressed pose
 for(int i=0;i<26;++i){cat->update(.1f);control->update(.1f);}
 cat->snapshot();Frame hearts=catFrame();cat=control;cat->snapshot();Frame plain=catFrame();cat=saved;
 assert(pink(hearts)>pink(plain)+20);
 for(int i=0;i<30;++i){cat->update(.1f);control->update(.1f);}
 cat->snapshot();Frame after=catFrame();cat=control;cat->snapshot();assert(std::abs(int(pink(after))-int(pink(catFrame())))<100); // tail phase intentionally differs after faster wag
 cat=saved;
 delete control;
 // At a fixed pose, compare the outer pink pixels before and after first spawn.
 Animation* fresh=makeGiftDog();assert(fresh&&fresh->begin());cat=fresh;
 auto outerPink=[](const Frame& f){int n=0;for(int y=0;y<240;++y)for(int x=0;x<240;++x){if(x>65&&x<175)continue;uint16_t c=f[y*240+x];if((c>>11)>10&&(c&31)>6&&int(c&31)*100>int(c>>11)*53&&int(c>>11)*2>int((c>>5)&63)+8)++n;}return n;};
 fresh->update(1.49f);fresh->snapshot();assert(outerPink(catFrame())==0);
 fresh->update(.35f);fresh->snapshot();assert(outerPink(catFrame())>0);
 delete fresh;cat=saved;
 delete cat;
 for(int dir=0;dir<8;++dir){Animation* snow=makeSnowman();assert(snow&&snow->begin());cat=snow;snow->snapshot();Frame start=catFrame();snow->tilt(dir*6.28318530718f/8);snow->update(.1f);assert(catFrame()==start);snow->snapshot();assert(catFrame()!=start);for(int i=0;i<120;++i){snow->update(.1f);snow->snapshot();catFrame();}delete snow;}
 Animation* ice=makeIceCrystal();assert(ice&&ice->begin());cat=ice;ice->snapshot();Frame iceStart=catFrame();ice->update(.4f);assert(catFrame()==iceStart);ice->snapshot();assert(catFrame()!=iceStart);for(int i=0;i<60;++i){ice->update(.1f);ice->snapshot();catFrame();}delete ice;
 Animation* santa=makeSantaSleigh();Animation* quiet=makeSantaSleigh();assert(santa&&quiet&&santa->begin()&&quiet->begin());cat=santa;santa->snapshot();Frame before=catFrame();santa->throwGift();santa->update(.3f);quiet->update(.3f);assert(catFrame()==before);santa->snapshot();Frame gift=catFrame();cat=quiet;quiet->snapshot();assert(gift!=catFrame());
 santa->update(1.15f);quiet->update(1.15f);cat=santa;santa->snapshot();Frame flash=catFrame();cat=quiet;quiet->snapshot();Frame normal=catFrame();int glow=0;for(int i=0;i<240*240;++i)if((flash[i]>>11)>(normal[i]>>11)+3)++glow;assert(glow>100);
 cat=santa;for(int i=0;i<60;++i){santa->update(.1f);santa->snapshot();catFrame();}delete santa;delete quiet;
 puts("Santa: gift flight, warm flash, recovery and strip bounds passed");
 puts("Ice Crystal: rotation, snapshot and strip bounds passed");
 puts("Snowman: eight azimuths, full cycle, snapshot and strip bounds passed");puts("Gift Dog animation: full loop, snapshot isolation and strip bounds passed");
 puts("Cover Flow renderer: nine covers, both directions, reordered slots, zoom, determinism and strip bounds passed");
}
''')
    flags=['-std=c++11','-O1','-g','-Wall','-Wextra']
    if os.environ.get('ECUBE_SANITIZE')=='1': flags+=['-fsanitize=address,undefined','-fno-omit-frame-pointer','-no-pie']
    exe=d/'cover-test'
    subprocess.run(['g++',*flags,'-I',str(d),'-I',str(engine),str(engine/'CoverFlow.cpp'),str(engine/'GiftCat.cpp'),str(engine/'Snowman.cpp'),str(engine/'IceCrystal.cpp'),str(engine/'SantaSleigh.cpp'),str(d/'test.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
