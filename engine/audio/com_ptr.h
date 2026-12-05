#pragma once
#include <utility>

namespace sacred {

// Besitzender COM-Zeiger für DirectSound (das SDK 7.1A hat noch kein Microsoft::WRL::ComPtr).
template <typename T>
class ComPtr {
public:
    ComPtr() = default;
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    ~ComPtr() { reset(); }

    void reset() {
        if (p_) p_->Release();
        p_ = nullptr;
    }
    T* get() const { return p_; }
    T* operator->() const { return p_; }
    explicit operator bool() const { return p_ != nullptr; }
    // Für Erzeugerfunktionen mit T** als Ausgabe.
    T** put() {
        reset();
        return &p_;
    }

private:
    T* p_ = nullptr;
};

}  // namespace sacred
