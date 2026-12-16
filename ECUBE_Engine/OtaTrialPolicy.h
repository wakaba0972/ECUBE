#pragma once
#include <stdint.h>
namespace ota_trial {
constexpr uint32_t MAGIC=0x45435431u, SLOT_A=0x10000u, SLOT_B=0x1f0000u;
constexpr uint32_t MAX_ATTEMPTS=3, HEALTH_MS=30000, HEALTH_FRAMES=60, DEADLINE_MS=90000;
enum Phase : uint32_t { Idle=0, Pending=1, Confirmed=2, RolledBack=3 };
enum Event : uint32_t { None=0, Downloading=1, TransferFailed=2, Staged=3, Healthy=4, Rejected=5, Interrupted=6 };
struct Record {
 uint32_t magic=MAGIC, phase=Idle, previous=0, target=0, previousBuild=0, targetBuild=0, attempts=0, rejected=0;
 uint8_t previousDigest[32]={};
 uint32_t event=None, eventBuild=0;
};
static_assert(sizeof(Record)==72,"journal layout changed");
inline bool slot(uint32_t a){return a==SLOT_A||a==SLOT_B;}
inline bool valid(const Record& r){
 if(r.magic!=MAGIC||r.phase>RolledBack||r.attempts>MAX_ATTEMPTS||r.rejected>2147483647u||r.event>Interrupted||r.eventBuild>2147483647u||(r.event!=None&&r.eventBuild<65))return false;
 if(r.phase==Idle)return !r.previous&&!r.target&&!r.previousBuild&&!r.targetBuild&&!r.attempts;
 return slot(r.previous)&&slot(r.target)&&r.previous!=r.target&&r.previousBuild>=65&&r.targetBuild>r.previousBuild&&r.targetBuild<=2147483647u;
}
inline bool ready(uint32_t elapsed,uint32_t frames){return elapsed>=HEALTH_MS&&frames>=HEALTH_FRAMES;}
inline bool allowed(const Record& r,uint32_t build){return valid(r)&&r.phase!=Pending&&build>r.rejected;}
inline Record idle(uint32_t rejected,Event event=None,uint32_t build=0){Record r;r.rejected=rejected;r.event=event;r.eventBuild=build;return r;}
inline void reject(Record& r){if(r.rejected<r.targetBuild)r.rejected=r.targetBuild;r.phase=RolledBack;r.event=Rejected;r.eventBuild=r.targetBuild;}
}
