#pragma once

#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace secsgem::hsms {

class HsmsTimer {
public:
    using Callback = std::function<void()>;

    HsmsTimer();
    ~HsmsTimer();

    void start(std::chrono::milliseconds delay, Callback callback);
    void cancel();

private:
    void worker_loop();

    std::mutex mutex_;
    std::condition_variable cv_;
    std::thread worker_;
    bool stop_{false};
    bool armed_{false};
    std::chrono::steady_clock::time_point deadline_{};
    Callback callback_{};
};

}  // namespace secsgem::hsms
