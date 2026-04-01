#include "secsgem/hsms/hsms_timer.hpp"

namespace secsgem::hsms {

HsmsTimer::HsmsTimer()
    : worker_(&HsmsTimer::worker_loop, this) {}

HsmsTimer::~HsmsTimer() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
        armed_ = false;
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void HsmsTimer::start(std::chrono::milliseconds delay, Callback callback) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        deadline_ = std::chrono::steady_clock::now() + delay;
        callback_ = std::move(callback);
        armed_ = true;
    }
    cv_.notify_all();
}

void HsmsTimer::cancel() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        armed_ = false;
        callback_ = {};
    }
    cv_.notify_all();
}

void HsmsTimer::worker_loop() {
    std::unique_lock<std::mutex> lock(mutex_);
    while (!stop_) {
        if (!armed_) {
            cv_.wait(lock, [this]() { return stop_ || armed_; });
            continue;
        }

        if (cv_.wait_until(lock, deadline_, [this]() { return stop_ || !armed_; })) {
            continue;
        }

        auto callback = callback_;
        armed_ = false;
        callback_ = {};
        lock.unlock();
        if (callback) {
            callback();
        }
        lock.lock();
    }
}

}  // namespace secsgem::hsms
