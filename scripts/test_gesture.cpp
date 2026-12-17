#include <cassert>
#include <cstdio>
#include "../ECUBE_Engine/Gesture.h"
int main(){
 using E=Gesture::Event;
 Gesture g;uint32_t t=0;
 auto tick=[&](bool menu,float p,float r,bool valid=true){t+=25;return g.poll(menu,valid,p,r,0,t);};
 auto hold=[&](bool menu,float p,float r,int n,E expected=E::None){for(int i=0;i<n;++i)assert(tick(menu,p,r)==(i==n-1?expected:E::None));};
 auto fresh=[&](){g=Gesture();tick(true,0,0);};
 hold(true,0,40,40);tick(true,0,0);hold(true,0,15,40);hold(true,0,16,16);hold(true,0,16,1,E::Right);
 hold(true,0,16,15);hold(true,0,16,1,E::Right);
 // Direction changes require only the 400 ms hold; no extra cooldown.
 hold(true,0,0,1);hold(true,0,-16,16);hold(true,0,-16,1,E::Left);
 hold(true,0,0,1);hold(true,25,0,16);hold(true,25,0,1,E::Enter);
 hold(false,-25,0,40); // neutral gate after entering
 tick(false,0,0);hold(false,-24,0,40);hold(false,-25,0,16);hold(false,-25,0,1,E::Exit);
 fresh();hold(true,16,16,40);hold(true,25,22,40);hold(true,24,0,40);hold(true,25,0,17,E::Enter);
 fresh();hold(true,0,16,8);tick(true,0,0,false);hold(true,0,16,40);tick(true,0,0);hold(true,0,16,17,E::Right);
 // Neutral re-arm after reset; timer wraps safely.
 g=Gesture();t=0xffffff00u;tick(true,0,0);hold(true,0,-16,17,E::Left);g.reset();tick(true,0,0);hold(true,0,16,16);hold(true,0,16,1,E::Right);
 // Puppy: all azimuths trigger once per neutral rearm, forward hold exits.
 for(int i=0;i<16;++i){g=Gesture();t=0;auto dog=[&](float p,float r){t+=25;return g.poll(false,true,p,r,0,t,true);};dog(0,0);
  float a=i*6.28318530718f/16, p=atanf(.60f*sinf(a))*57.29578f,r=atanf(.60f*cosf(a))*57.29578f;
  for(int j=0;j<16;++j)assert(dog(p,r)==E::None);assert(dog(p,r)==E::Pet);
  for(int j=0;j<20;++j)assert(dog(p,r)==E::None);
  dog(0,0);for(int j=0;j<16;++j)assert(dog(p,r)==E::None);assert(dog(p,r)==E::Pet);
 }
 g=Gesture();t=0;auto dog=[&](float p,float r){t+=25;return g.poll(false,true,p,r,0,t,true);};dog(0,0);
 for(int j=0;j<16;++j)assert(dog(-30,0)==E::None);assert(dog(-30,0)==E::Pet);
 for(int j=0;j<43;++j)assert(dog(-30,0)==E::None);assert(dog(-30,0)==E::Exit);
 // All 16 azimuths including front; no repeat until neutral. Pure forward
 // has a separate 1500 ms exit timer, without changing other apps.
 for(int i=0;i<16;++i){g=Gesture();t=0;auto snow=[&](float p,float r){t+=25;return g.poll(false,true,p,r,0,t,false,true);};snow(0,0);
  float a=i*6.28318530718f/16, p=atanf(.60f*sinf(a))*57.29578f,r=atanf(.60f*cosf(a))*57.29578f;
  for(int j=0;j<16;++j)assert(snow(p,r)==E::None);assert(snow(p,r)==E::SnowTilt);
  assert(fabsf(remainderf(g.snowAngle()-a,6.28318530718f))<.0001f);
  for(int j=0;j<20;++j)assert(snow(p,r)==E::None);
  snow(0,0);for(int j=0;j<16;++j)assert(snow(p,r)==E::None);assert(snow(p,r)==E::SnowTilt);
 }
 g=Gesture();t=0;auto snow=[&](float p,float r){t+=25;return g.poll(false,true,p,r,0,t,false,true);};snow(0,0);
 for(int j=0;j<16;++j)assert(snow(-30,0)==E::None);assert(snow(-30,0)==E::SnowTilt);
 for(int j=0;j<43;++j)assert(snow(-30,0)==E::None);assert(snow(-30,0)==E::Exit);
 g=Gesture();t=0;auto santa=[&](float p,float r){t+=25;return g.poll(false,true,p,r,0,t,false,false,true);};santa(0,0);
 for(int j=0;j<16;++j)assert(santa(25,0)==E::None);assert(santa(25,0)==E::GiftThrow);
 for(int j=0;j<40;++j)assert(santa(25,0)==E::None);santa(0,0);
 for(int j=0;j<16;++j)assert(santa(-25,0)==E::None);assert(santa(-25,0)==E::Exit);
 puts("Gesture: 16 degree browse, 400 ms hold, no cooldown, direction changes, neutral gate and timer wrap passed");
}
