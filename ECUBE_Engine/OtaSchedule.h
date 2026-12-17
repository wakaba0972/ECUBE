#pragma once
#include <stdint.h>
// Taiwan UTC+8. Scheduled checks only in the 00:00 and 00:05 minute windows.
class OtaSchedule {
 static constexpr int64_t DAY=86400, OFFSET=28800, RETRY=300, WINDOW=60;
 enum Kind { Daily, DailyRetry }; Kind kind=Daily;
 int64_t due=0, cycle=0; bool wall=false;
 static int64_t midnight(int64_t t){return ((t+OFFSET)/DAY)*DAY-OFFSET;}
 void nextDay(int64_t now){wall=true;kind=Daily;due=midnight(now)+DAY;}
 void noClock(){wall=false;kind=Daily;due=0;}
 public:
 enum class BootResult { Success, Failed, Skipped };
 void boot(BootResult /*result*/,bool valid,int64_t now,int64_t /*started*/){
  if(valid)nextDay(now);else noClock();
 }
 bool ready(bool valid,int64_t now,int64_t /*mono*/){
  if(!valid){noClock();return false;}
  if(!wall){nextDay(now);return false;}
  if(now<due)return false;
  if(now>=due+WINDOW){nextDay(now);return false;}
  return true;
 }
 void start(int64_t now,int64_t /*mono*/){if(kind==Daily)cycle=midnight(now);}
 void finish(bool ok,bool valid,int64_t now,int64_t /*mono*/){
  if(!valid){noClock();return;}
  if(!ok&&wall&&kind==Daily&&midnight(now)==cycle&&now<cycle+RETRY+WINDOW){kind=DailyRetry;due=cycle+RETRY;return;}
  nextDay(now);
 }
 int64_t deadline()const{return due;}
 bool usesWallClock()const{return wall;}
 bool isRetry()const{return kind==DailyRetry;}
};
