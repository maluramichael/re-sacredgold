#include "platform/counter.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace sacred {

uint64_t high_res_frequency() {
#ifdef _WIN32
    static const uint64_t frequency = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return uint64_t(f.QuadPart);
    }();
    return frequency;
#else
    return 1000000000u;  // re::high_res_counter counts nanoseconds here
#endif
}

}  // namespace sacred
