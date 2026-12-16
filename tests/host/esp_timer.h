#pragma once
#include <chrono>
#include <stdint.h>
extern int64_t mockTimerAdvance,mockTimerOffset;
inline int64_t esp_timer_get_time(){mockTimerOffset+=mockTimerAdvance;return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()+mockTimerOffset;}
