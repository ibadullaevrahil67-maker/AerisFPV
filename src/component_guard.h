#pragma once
#include <exception>
#include <cstdio>
#include <utility>
#include <mutex>
#include <vector>
namespace fpv {
// Every worker / Win32 callback keeps exceptions inside its owning component.
// This does not catch SEH corruption or pretend that failed work succeeded.
template<class Work, class Failure>
bool component_step(Work&& work, Failure&& failure) noexcept {
    try { std::forward<Work>(work)(); return true; }
    catch (const std::exception& e) {
        try { failure(e.what()); } catch (...) { std::fputs("Aeris: component failure reporting failed\n", stderr); }
    }
    catch (...) {
        try { failure("unknown_cpp_exception"); } catch (...) { std::fputs("Aeris: component failure reporting failed\n", stderr); }
    }
    return false;
}
}

namespace fpv {
// Callbacks enqueue facts; only the effects owner mutates Bridge state.
template<class T> class ComponentInbox {
    std::mutex mutex_;
    std::vector<T> pending_;
    bool overflow_{};
public:
    struct Batch { std::vector<T> values; bool overflow{}; };
    void push(T value, bool critical=false) {
        std::lock_guard lock(mutex_);
        if(pending_.size()>=1024) {
            overflow_=true;
            if(!critical)return;
            pending_.erase(pending_.begin());
        }
        pending_.push_back(std::move(value));
    }
    Batch drain() {
        std::lock_guard lock(mutex_);
        Batch result;result.values.swap(pending_);result.overflow=std::exchange(overflow_,false);return result;
    }
};
}
