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
 // Dog short tilt and gradual return pet once; long tilt exits.
 g=Gesture();t=0;
 auto dog=[&](float p){t+=25;return g.poll(false,true,p,0,0,t,true);};
 assert(dog(0)==E::None);for(int i=0;i<9;++i)assert(dog(-25)==E::None);
 assert(dog(-18)==E::None);assert(dog(0)==E::Pet);assert(dog(0)==E::None);
 for(int i=0;i<48;++i)assert(dog(-25)==E::None);assert(dog(-25)==E::Exit);
 assert(dog(0)==E::None);
 puts("Gesture: 16 degree browse, 400 ms hold, no cooldown, direction changes, neutral gate and timer wrap passed");
}
