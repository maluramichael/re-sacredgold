#include "platform/row_pool.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <thread>
#endif

namespace sacred {

int processor_count() {
#ifdef _WIN32
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    return si.dwNumberOfProcessors > 0 ? int(si.dwNumberOfProcessors) : 1;
#else
    const unsigned n = std::thread::hardware_concurrency();
    return n > 0 ? int(n) : 1;
#endif
}

RowPool::RowPool(int slots) {
    const int step = slots < 1 ? 1 : slots;
    for (int k = 1; k < step; ++k) {
        workers_.push_back(std::make_unique<Worker>());
        Worker* w = workers_.back().get();
        w->thread = std::make_unique<Thread>(
            [this, w, k, step] {
                while (!stop_) {
                    if (!w->go.wait(500)) continue;
                    if (stop_) break;
                    try {
                        (*job_)(k, step);
                    } catch (...) {  // NOLINT(bugprone-empty-catch): ein Fehler im Job darf den Faden nicht beenden
                    }
                    w->done.set();
                }
            },
            false);
    }
}

RowPool::~RowPool() {
    stop_ = true;
    for (auto& w : workers_) w->go.set();
    for (auto& w : workers_) w->thread->join();
}

void RowPool::run(const std::function<void(int, int)>& job) {
    const int step = slots();
    job_ = &job;
    for (auto& w : workers_) w->go.set();
    job(0, step);
    for (auto& w : workers_)
        while (!w->done.wait(1000)) {
        }
    job_ = nullptr;
}

}  // namespace sacred
