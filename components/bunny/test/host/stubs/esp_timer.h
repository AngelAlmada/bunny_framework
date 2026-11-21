#pragma once
#include <stdint.h>
#include <chrono>

#ifdef __cplusplus
extern "C" {
#endif

inline int64_t esp_timer_get_time(void) {
    static auto s_start = std::chrono::steady_clock::now();
    auto now = std::chrono::steady_clock::now();
    return std::chrono::duration_cast<std::chrono::microseconds>(now - s_start).count();
}

#ifdef __cplusplus
}
#endif
