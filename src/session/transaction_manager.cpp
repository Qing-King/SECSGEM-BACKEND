#include "secsgem/session/transaction_manager.hpp"

#include <stdexcept>

namespace secsgem::session {

std::uint32_t TransactionManager::allocate_system_bytes() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (next_system_bytes_ == 0) {
        next_system_bytes_ = 1;
    }
    return next_system_bytes_++;
}

std::future<secsgem::secs2::Secs2Message> TransactionManager::register_request(
    std::uint32_t system_bytes,
    std::chrono::milliseconds timeout,
    std::string summary) {
    auto promise = std::make_shared<std::promise<secsgem::secs2::Secs2Message>>();
    auto future = promise->get_future();

    std::lock_guard<std::mutex> lock(mutex_);
    pending_[system_bytes] = PendingRequest{
        promise,
        std::chrono::steady_clock::now() + timeout,
        std::move(summary),
    };
    return future;
}

bool TransactionManager::complete_response(std::uint32_t system_bytes,
                                           const secsgem::secs2::Secs2Message& message) {
    std::shared_ptr<std::promise<secsgem::secs2::Secs2Message>> promise;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = pending_.find(system_bytes);
        if (it == pending_.end()) {
            return false;
        }
        promise = it->second.promise;
        pending_.erase(it);
    }

    promise->set_value(message);
    return true;
}

std::vector<std::string> TransactionManager::expire_timeouts() {
    std::vector<std::pair<std::shared_ptr<std::promise<secsgem::secs2::Secs2Message>>, std::string>> expired;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto now = std::chrono::steady_clock::now();
        for (auto it = pending_.begin(); it != pending_.end();) {
            if (it->second.deadline <= now) {
                expired.push_back({it->second.promise, it->second.summary});
                it = pending_.erase(it);
            } else {
                ++it;
            }
        }
    }

    std::vector<std::string> summaries;
    summaries.reserve(expired.size());
    for (auto& entry : expired) {
        entry.first->set_exception(std::make_exception_ptr(std::runtime_error("transaction timeout")));
        summaries.push_back(entry.second);
    }
    return summaries;
}

std::size_t TransactionManager::pending_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return pending_.size();
}

}  // namespace secsgem::session
