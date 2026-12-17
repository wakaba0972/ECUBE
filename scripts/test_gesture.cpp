#include <cassert>
#include <cstdio>
#include <initializer_list>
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
 // All azimuths; forward below exit threshold still interacts.
 for(int mode=0;mode<3;++mode){
  E interaction=mode==0?E::Pet:mode==1?E::SnowTilt:E::GiftThrow;
  auto omni=[&](float p,float r){t+=25;return g.poll(false,true,p,r,0,t,mode==0,mode==1,mode==2);};
  for(int i=0;i<16;++i){g=Gesture();t=0;omni(0,0);
   float a=i*6.28318530718f/16, p=atanf(.40f*sinf(a))*57.29578f,r=atanf(.40f*cosf(a))*57.29578f;
   for(int j=0;j<16;++j)assert(omni(p,r)==E::None);assert(omni(p,r)==interaction);
   if(mode==1)assert(fabsf(remainderf(g.snowAngle()-a,6.28318530718f))<.0001f);
   for(int j=0;j<20;++j)assert(omni(p,r)==E::None);
   omni(0,0);for(int j=0;j<16;++j)assert(omni(p,r)==E::None);assert(omni(p,r)==interaction);
  }
  // Same exit angle, roll tolerance, hold and neutral gate as ordinary pages.
  for(float r:{0.f,14.f}){g=Gesture();t=0;omni(0,0);for(int j=0;j<16;++j)assert(omni(-25,r)==E::None);assert(omni(-25,r)==E::Exit);}
  g=Gesture();t=0;omni(0,0);for(int j=0;j<16;++j)assert(omni(-20,0)==E::None);assert(omni(-20,0)==interaction);
  for(int j=0;j<16;++j)assert(omni(-25,0)==E::None);assert(omni(-25,0)==E::Exit);
 }
 puts("Gesture: unified 400 ms exit and omni interactions passed");
}
