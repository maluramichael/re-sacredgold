#include "platform/thread.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <condition_variable>
#include <mutex>
#include <thread>
#endif

namespace sacred {

#ifdef _WIN32

struct Event::Impl {
    HANDLE h = nullptr;
};

Event::Event() : impl_(new Impl) {
    impl_->h = CreateEventA(nullptr, FALSE, FALSE, nullptr);
}

Event::~Event() {
    if (impl_->h) CloseHandle(impl_->h);
}

void Event::set() {
    if (impl_->h) SetEvent(impl_->h);
}

bool Event::wait(uint32_t timeout_ms) {
    return impl_->h && WaitForSingleObject(impl_->h, timeout_ms) == WAIT_OBJECT_0;
}

struct Thread::Impl {
    HANDLE h = nullptr;
    std::function<void()> fn;
    static DWORD WINAPI entry(LPVOID self) {
        static_cast<Impl*>(self)->fn();
        return 0;
    }
};

Thread::Thread(std::function<void()> fn, bool below_normal) : impl_(new Impl) {
    impl_->fn = std::move(fn);
    impl_->h = CreateThread(nullptr, 0, &Impl::entry, impl_.get(), 0, nullptr);
    if (impl_->h && below_normal) SetThreadPriority(impl_->h, THREAD_PRIORITY_BELOW_NORMAL);
}

void Thread::join() {
    if (!impl_->h) return;
    WaitForSingleObject(impl_->h, INFINITE);
    CloseHandle(impl_->h);
    impl_->h = nullptr;
}

#else

struct Event::Impl {
    std::mutex m;
    std::condition_variable cv;
    bool signaled = false;
};

Event::Event() : impl_(new Impl) {}
Event::~Event() = default;

void Event::set() {
    {
        std::lock_guard<std::mutex> lock(impl_->m);
        impl_->signaled = true;
    }
    impl_->cv.notify_one();
}

bool Event::wait(uint32_t timeout_ms) {
    std::unique_lock<std::mutex> lock(impl_->m);
    impl_->cv.wait_for(lock, std::chrono::milliseconds(timeout_ms), [this] { return impl_->signaled; });
    const bool got = impl_->signaled;
    impl_->signaled = false;
    return got;
}

struct Thread::Impl {
    std::thread t;
};

Thread::Thread(std::function<void()> fn, bool) : impl_(new Impl) {
    impl_->t = std::thread(std::move(fn));  // Priorität: macOS regelt das selbst, der Lader ist nicht dringend
}

void Thread::join() {
    if (impl_->t.joinable()) impl_->t.join();
}

#endif

Thread::~Thread() {
    join();
}

}  // namespace sacred
