#pragma once
// When the performance display (anvil re/perf.h) may show: never in a run whose pictures are compared or published.

namespace sacred {

struct PerformanceRun {
    bool autopilot = false;   // autopilot and showcase, their recordings included
    bool background = false;  // hidden test runs
    bool shot = false;        // -shot
    bool script = false;      // -script
    bool test = false;        // SACRED_PERF_TEST: a test of the display itself in a hidden run
};

inline bool performance_display_allowed(const PerformanceRun& r) {
    return !r.autopilot && !r.shot && !r.script && (!r.background || r.test);
}

}  // namespace sacred
