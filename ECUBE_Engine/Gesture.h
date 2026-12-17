#pragma once
#include <stdint.h>
#include <math.h>
// One main-loop owner; neutral re-arm prevents a gesture crossing app boundaries.
constexpr float COVER_ROLL_SIGN=1.f, COVER_BACK_SIGN=1.f;
constexpr float COVER_BROWSE_DEG=16.f, COVER_ENTER_DEG=25.f, COVER_EXIT_DEG=25.f;
constexpr uint32_t COVER_HOLD_MS=400;
constexpr uint32_t SNOW_EXIT_HOLD_MS=1500;
constexpr float SNOW_TILT_DEG=16.f;
class Gesture {
 public:
 enum Event {None,Left,Right,Enter,Exit,Pet,SnowTilt};
 void reset(){armed=false;candidate=None;sampled=false;snowLatched=false;forwardHeld=false;}
 float snowAngle()const{return directionAngle;}
 Event poll(bool menu,bool valid,float pitch,float roll,float /*yaw*/,uint32_t now,bool petMode=false,bool snowMode=false){
  bool gap=sampled&&uint32_t(now-last)>150;last=now;sampled=true;
  if(!valid||gap){reset();return None;}
  bool neutral=fabsf(pitch)<12&&fabsf(roll)<12;
  if(!armed){if(neutral)armed=true;return None;}
  roll*=COVER_ROLL_SIGN;pitch*=COVER_BACK_SIGN;
  // Snowman alone reserves a sustained forward tilt for exit; all azimuths
  // including forward can trigger a head roll. The exit timer survives the roll.
  if(!menu&&snowMode){
   bool forward=fabsf(roll)<12.f&&pitch<=-COVER_EXIT_DEG;
   if(forward){if(!forwardHeld){forwardHeld=true;forwardSince=now;}else if(uint32_t(now-forwardSince)>=SNOW_EXIT_HOLD_MS){reset();return Exit;}}
   else forwardHeld=false;
   if(neutral){snowLatched=false;candidate=None;return None;}
   if(snowLatched)return None;
   // Each plane is atan2(horizontal gravity, vertical gravity). Tangents
   // reconstruct the horizontal direction for upright tilts; clamp at 80°.
   float p=fmaxf(-80.f,fminf(80.f,pitch)),r=fmaxf(-80.f,fminf(80.f,roll));
   float x=tanf(r*.01745329252f),z=tanf(p*.01745329252f);
   if(x*x+z*z<tanf(SNOW_TILT_DEG*.01745329252f)*tanf(SNOW_TILT_DEG*.01745329252f)){candidate=None;return None;}
   if(candidate!=SnowTilt){candidate=SnowTilt;since=now;return None;}
   if(uint32_t(now-since)>=COVER_HOLD_MS){directionAngle=atan2f(z,x);snowLatched=true;candidate=None;return SnowTilt;}
   return None;
  }
  Event e=None;
  if(menu){
   if(fabsf(pitch)<15&&fabsf(roll)>=COVER_BROWSE_DEG)e=roll>0?Right:Left;
   else if(fabsf(roll)<15&&pitch>=COVER_ENTER_DEG)e=Enter;
  }else{
   if(fabsf(roll)<15&&pitch<=-COVER_EXIT_DEG)e=Exit;
   else if(petMode&&((fabsf(pitch)<15&&fabsf(roll)>=COVER_BROWSE_DEG)||(fabsf(roll)<15&&pitch>=COVER_ENTER_DEG)))e=Pet;
  }
  if(e!=candidate){candidate=e;since=now;return None;}
  if(e!=None&&uint32_t(now-since)>=COVER_HOLD_MS){
   since=now;if(e==Enter||e==Exit||e==Pet)reset();return e;
  }return None;
 }
 private:
 bool armed=false,sampled=false,snowLatched=false,forwardHeld=false; float directionAngle=0;uint32_t forwardSince=0; Event candidate=None;uint32_t last=0,since=0;
};
