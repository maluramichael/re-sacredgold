#include "platform/clock.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>

#include <chrono>
#include <thread>
#endif

namespace sacred {

#ifdef _WIN32

uint32_t tick_ms() {
    return GetTickCount();
}

double now_seconds() {
    static const LARGE_INTEGER freq = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return f;
    }();
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return double(now.QuadPart) / double(freq.QuadPart);
}

uint64_t high_res_counter() {
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return uint64_t(c.QuadPart);
}

uint32_t process_id() {
    return GetCurrentProcessId();
}

void sleep_ms(uint32_t ms) {
    Sleep(ms);
}

#else

double now_seconds() {
    using clock = std::chrono::steady_clock;
    return std::chrono::duration<double>(clock::now().time_since_epoch()).count();
}

uint32_t tick_ms() {
    return uint32_t(uint64_t(now_seconds() * 1000.0));
}

uint64_t high_res_counter() {
    using clock = std::chrono::steady_clock;
    return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(clock::now().time_since_epoch()).count());
}

uint32_t process_id() {
    return uint32_t(::getpid());
}

void sleep_ms(uint32_t ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

#endif

}  // namespace sacred
