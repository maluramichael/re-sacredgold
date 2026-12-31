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

uint64_t high_res_frequency() {
    static const uint64_t frequency = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return uint64_t(f.QuadPart);
    }();
    return frequency;
}

double now_seconds() {
    return double(high_res_counter()) / double(high_res_frequency());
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

uint64_t high_res_frequency() {
    return 1000000000u;  // high_res_counter counts nanoseconds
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
