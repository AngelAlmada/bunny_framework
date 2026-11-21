#pragma once

#ifdef _MSC_VER
#include <chrono>

struct timeval {
    long tv_sec;
    long tv_usec;
};

inline int gettimeofday(struct timeval* tv, void* tz) {
    (void)tz;
    if (tv) {
        auto now = std::chrono::system_clock::now();
        auto epoch = now.time_since_epoch();
        auto sec = std::chrono::duration_cast<std::chrono::seconds>(epoch);
        auto usec = std::chrono::duration_cast<std::chrono::microseconds>(epoch - sec);
        tv->tv_sec = (long)sec.count();
        tv->tv_usec = (long)usec.count();
    }
    return 0;
}
#else
#include_next <sys/time.h>
#endif
