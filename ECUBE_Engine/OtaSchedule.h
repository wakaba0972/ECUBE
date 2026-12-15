#pragma once
#include <stdint.h>
// All wall-clock deadlines are UTC seconds, converted to Taiwan UTC+8.
// Monotonic seconds are supplied by esp_timer_get_time(), not 32-bit millis().
class OtaSchedule {
 static constexpr int64_t DAY=86400, OFFSET=28800, RETRY=300;
 enum Kind { BootRetry, Daily, DailyRetry, UnknownDaily, UnknownRetry };
 Kind kind=Daily;
 int64_t due=0, cycle=0;
 bool wall=false;
 static int64_t midnight(int64_t t){return ((t+OFFSET)/DAY)*DAY-OFFSET;}
 void nextDay(int64_t now){wall=true;kind=Daily;due=midnight(now)+DAY;}
 void fallback(int64_t start){wall=false;kind=UnknownDaily;due=start+DAY;}
 public:
 void boot(bool ok,bool valid,int64_t now,int64_t started){
  if(valid){
   // Keep the midnight cycle; otherwise give a failed boot one retry.
   if(!ok&&now-midnight(now)<RETRY){wall=true;kind=DailyRetry;due=midnight(now)+RETRY;}
   else if(!ok&&now+RETRY<midnight(now)+DAY){wall=true;kind=BootRetry;cycle=started;due=now+RETRY;}
   else nextDay(now);
   return;
  }
  if(ok){fallback(started);return;}
  wall=false;kind=BootRetry;cycle=started;due=started+RETRY;
 }
 bool ready(bool valid,int64_t now,int64_t mono){
  // A newly synchronized clock replaces an unsynchronized daily deadline.
  // Preserve any already-scheduled boot retry.
  if(valid&&!wall&&(kind==UnknownDaily)){nextDay(now);}
  if(wall&&!valid){if(kind==BootRetry){wall=false;due=mono+RETRY;}else fallback(mono);return false;}
  return (wall?now:mono)>=due;
 }
 void start(int64_t now,int64_t mono){
  if(kind==Daily)cycle=midnight(now);
  else if(kind==UnknownDaily)cycle=mono;
 }
 void finish(bool ok,bool valid,int64_t now,int64_t mono){
  if(ok){if(valid)nextDay(now);else fallback(mono);return;}
  switch(kind){
   case BootRetry: if(valid)nextDay(now);else fallback(cycle);break;
   case Daily:
    if(valid&&midnight(now)==cycle){wall=true;kind=DailyRetry;due=cycle+RETRY;}
    else if(valid)nextDay(now);else fallback(mono);
    break;
   case DailyRetry: if(valid)nextDay(now);else fallback(mono);break;
   case UnknownDaily:
    if(valid){if(now-midnight(now)<RETRY){wall=true;kind=DailyRetry;due=midnight(now)+RETRY;}else nextDay(now);}
    else {wall=false;kind=UnknownRetry;due=cycle+RETRY;}break;
   case UnknownRetry: if(valid)nextDay(now);else fallback(cycle);break;
  }
 }
 int64_t deadline() const{return due;}
 bool usesWallClock() const{return wall;}
};
