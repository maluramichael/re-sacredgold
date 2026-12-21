#pragma once
// Fäden für zeilenweise geteilte Arbeit (Software-Rasterer der Heldenwahl): run() ruft job(start, step) einmal je
// Platz auf, Platz 0 im aufrufenden Faden, und kehrt zurück, wenn alle fertig sind. Ein Job rechnet nur die Zeilen
// y mit y % step == start. Eine Maschine mit einem Prozessor bekommt keine Zusatzfäden.
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

#include "platform/thread.h"

namespace sacred {

// Zahl der Prozessoren (mindestens 1).
int processor_count();

class RowPool {
public:
    // slots: Zahl der Plätze einschließlich des aufrufenden Fadens (mindestens 1).
    explicit RowPool(int slots);
    ~RowPool();
    RowPool(const RowPool&) = delete;
    RowPool& operator=(const RowPool&) = delete;
    RowPool(RowPool&&) = delete;
    RowPool& operator=(RowPool&&) = delete;

    int slots() const { return int(workers_.size()) + 1; }
    void run(const std::function<void(int start, int step)>& job);

private:
    struct Worker {
        Event go, done;
        std::unique_ptr<Thread> thread;
    };
    void work(Worker& w, int start, int step);
    std::vector<std::unique_ptr<Worker>> workers_;
    const std::function<void(int, int)>* job_ = nullptr;
    std::atomic<bool> stop_{false};
};

}  // namespace sacred
