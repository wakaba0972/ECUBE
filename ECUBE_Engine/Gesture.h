#pragma once
#include <stdint.h>
#include <math.h>
// One main-loop owner; neutral re-arm prevents a gesture crossing app boundaries.
constexpr float COVER_ROLL_SIGN=1.f, COVER_BACK_SIGN=1.f;
constexpr float COVER_BROWSE_DEG=16.f, COVER_ENTER_DEG=25.f, COVER_EXIT_DEG=25.f;
constexpr uint32_t COVER_HOLD_MS=400;
class Gesture {
 public:
 enum Event {None,Left,Right,Enter,Exit,Pet};
 void reset(){armed=false;candidate=None;sampled=false;}
 Event poll(bool menu,bool valid,float pitch,float roll,float /*yaw*/,uint32_t now,bool petMode=false){
  bool gap=sampled&&uint32_t(now-last)>150;last=now;sampled=true;
  if(!valid||gap){reset();return None;}
  bool neutral=fabsf(pitch)<12&&fabsf(roll)<12;
  if(!armed){if(neutral)armed=true;return None;}
  roll*=COVER_ROLL_SIGN;pitch*=COVER_BACK_SIGN;
  Event e=None;
  if(menu){
   if(fabsf(pitch)<15&&fabsf(roll)>=COVER_BROWSE_DEG)e=roll>0?Right:Left;
   else if(fabsf(roll)<15&&pitch>=COVER_ENTER_DEG)e=Enter;
  }else if(fabsf(roll)<15&&pitch<=-COVER_EXIT_DEG)e=Exit;
  if(petMode&&!menu&&candidate==Exit&&e==None&&!neutral&&fabsf(roll)<15&&pitch<0){return None;}
  if(petMode&&!menu&&candidate==Exit&&e==None&&neutral&&uint32_t(now-since)>=100&&uint32_t(now-since)<1200){reset();return Pet;}
  if(e!=candidate){candidate=e;since=now;return None;}
  if(e!=None&&uint32_t(now-since)>=(petMode&&!menu&&e==Exit?1200u:COVER_HOLD_MS)){
   since=now;if(e==Enter||e==Exit)reset();return e;
  }return None;
 }
 private:
 bool armed=false,sampled=false; Event candidate=None;uint32_t last=0,since=0;
};
