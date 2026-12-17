#include "../ECUBE_Engine/OtaSchedule.h"
#include "../ECUBE_Engine/HttpDate.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
int main(){
 using B=OtaSchedule::BootResult;
 const int64_t D=86400,m=ecubeHttpDate("Tue, 15 Dec 2026 16:00:00 GMT");assert(m>0);
 for(auto result:{B::Success,B::Failed,B::Skipped}){
  OtaSchedule a;a.boot(result,true,m-3600,10);assert(a.deadline()==m);assert(!a.ready(true,m-3300,310));assert(a.ready(true,m,3610));a.start(m,3610);
  a.finish(false,true,m+15,3625);assert(a.isRetry()&&a.deadline()==m+300);assert(!a.ready(true,m+299,3909));assert(a.ready(true,m+300,3910));a.start(m+300,3910);a.finish(false,true,m+315,3925);assert(a.deadline()==m+D&&!a.isRetry());
  OtaSchedule b;b.boot(result,true,m+20,10);assert(b.deadline()==m+D);assert(!b.ready(true,m+300,290));
  OtaSchedule c;c.boot(result,false,0,10);assert(!c.usesWallClock());assert(!c.ready(false,0,310));assert(!c.ready(false,0,86410));assert(!c.ready(true,m+10000,90000));assert(c.deadline()==m+D);
 }
 OtaSchedule a;a.boot(B::Success,true,m-1,0);assert(a.ready(true,m,1));a.start(m,1);a.finish(true,true,m+20,21);assert(a.deadline()==m+D&&!a.isRetry());
 OtaSchedule late;late.boot(B::Failed,true,m-10,0);assert(!late.ready(true,m+60,70));assert(late.deadline()==m+D);
 OtaSchedule retry;retry.boot(B::Success,true,m-10,0);assert(retry.ready(true,m+1,11));retry.start(m+1,11);retry.finish(false,true,m+10,20);assert(!retry.ready(true,m+360,370));assert(retry.deadline()==m+D);
 OtaSchedule slow;slow.boot(B::Success,true,m-10,0);assert(slow.ready(true,m,10));slow.start(m,10);slow.finish(false,true,m+400,410);assert(slow.deadline()==m+D);
 OtaSchedule lost;lost.boot(B::Success,true,m-10,0);assert(!lost.ready(false,0,10));assert(!lost.usesWallClock());assert(!lost.ready(true,m+1,11));assert(lost.deadline()==m+D);
 puts("OTA schedule: boot outcomes, midnight-only retry, missed windows and clock loss passed");
}
