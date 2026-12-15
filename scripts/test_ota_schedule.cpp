// Host-only test: g++ -std=c++11 -Wall -Wextra -pedantic scripts/test_ota_schedule.cpp -o /tmp/ota-test && /tmp/ota-test
#include "../ECUBE_Engine/OtaSchedule.h"
#include "../ECUBE_Engine/HttpDate.h"
#include <cassert>
#include <cstdio>
int main(){
 const int64_t D=86400;
 const int64_t m=ecubeHttpDate("Tue, 15 Dec 2026 16:00:00 GMT"); // Dec 16, 00:00 Taiwan
 assert(m>0);
 // Successful boot before midnight -> one check at local midnight.
 OtaSchedule a; a.boot(true,true,m-3600,10);assert(a.usesWallClock()&&a.deadline()==m);
 assert(!a.ready(true,m-1,3599));assert(a.ready(true,m,3600));a.start(m,3600);
 // Failure -> only retry at 00:05, regardless of 15s WiFi timeout.
 a.finish(false,true,m+15,3615);assert(a.deadline()==m+300);
 assert(!a.ready(true,m+299,3899));assert(a.ready(true,m+300,3900));a.start(m+300,3900);
 a.finish(false,true,m+315,3915);assert(a.deadline()==m+D);assert(!a.ready(true,m+360,3960));
 // Repeat on subsequent day, success skips retry.
 assert(a.ready(true,m+D,90000));a.start(m+D,90000);a.finish(true,true,m+D+20,90020);assert(a.deadline()==m+2*D);
 // Boot with known time and failure outside midnight: one five-minute retry.
 OtaSchedule b;b.boot(false,true,m+36000,10);assert(b.deadline()==m+36300);
 assert(!b.ready(true,m+36299,309));assert(b.ready(true,m+36300,310));b.start(m+36300,310);
 b.finish(false,true,m+36315,325);assert(b.deadline()==m+D);
 // If midnight arrives first, use the normal daily cycle.
 OtaSchedule near;near.boot(false,true,m-100,10);assert(near.deadline()==m);
 // Successful boot retry resumes the normal schedule.
 OtaSchedule success;success.boot(false,true,m+36000,10);assert(success.ready(true,m+36300,310));success.start(m+36300,310);success.finish(true,true,m+36315,325);assert(success.deadline()==m+D);
 // Boot in midnight window with known clock and failure -> 00:05.
 OtaSchedule c;c.boot(false,true,m+20,10);assert(c.deadline()==m+300);
 assert(c.ready(true,m+300,300));c.start(m+300,300);c.finish(true,true,m+315,315);assert(c.deadline()==m+D);
 // No usable clock at boot: 5 minute retry, then fixed 24 hour cycle.
 OtaSchedule d;d.boot(false,false,0,10);assert(!d.usesWallClock()&&d.deadline()==310);
 assert(!d.ready(false,0,309));assert(d.ready(false,0,310));d.start(0,310);d.finish(false,false,0,325);assert(d.deadline()==10+D);
 assert(d.ready(false,0,10+D));d.start(0,10+D);d.finish(false,false,0,25+D);assert(d.deadline()==310+D);
 assert(d.ready(false,0,310+D));d.start(0,310+D);d.finish(false,false,0,325+D);assert(d.deadline()==10+2*D);
 // Recover actual time at the next relative check -> Taiwan midnight.
 assert(d.ready(false,0,10+2*D));d.start(0,10+2*D);d.finish(true,true,m+10000,25+2*D);assert(d.usesWallClock()&&d.deadline()==m+D);
 // Manual/browser clock sync does not cancel the pending boot retry.
 OtaSchedule e;e.boot(false,false,0,10);assert(!e.ready(true,m-50,50));assert(!e.usesWallClock()&&e.deadline()==310);
 assert(e.ready(true,m+210,310));e.start(m+210,310);e.finish(false,true,m+225,325);assert(e.usesWallClock()&&e.deadline()==m+D);
 // Deferred check after midnight (busy AP): overdue retry runs only once.
 OtaSchedule f;f.boot(true,true,m-10,0);assert(f.ready(true,m+600,610));f.start(m+600,610);f.finish(false,true,m+615,625);assert(f.ready(true,m+615,625));f.start(m+615,625);f.finish(false,true,m+630,640);assert(f.deadline()==m+D);
 // Clock loss falls back to monotonic time rather than stalling indefinitely.
 OtaSchedule g;g.boot(true,true,m-100,0);assert(!g.ready(false,0,100));assert(!g.usesWallClock()&&g.deadline()==100+D);
 // Test monotonic deadline beyond 32-bit millis rollover.
 OtaSchedule h;h.boot(false,false,0,4294970);assert(h.ready(false,0,4295270));h.start(0,4295270);h.finish(false,false,0,4295285);assert(h.deadline()==4294970+D);
 puts("OTA schedule tests passed (midnight, retry, boot, clock recovery/loss, deferred checks, uptime rollover)");
}
