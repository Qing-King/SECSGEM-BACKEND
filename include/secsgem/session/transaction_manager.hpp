#pragma once

#include <chrono>
#include <future>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "secsgem/secs2/secs2_message.hpp"

namespace secsgem::session {

class TransactionManager {
public:
    std::uint32_t allocate_system_bytes();
    std::future<secsgem::secs2::Secs2Message> register_request(std::uint32_t system_bytes,
                                                               std::chrono::milliseconds timeout,
                                                               std::string summary);
    bool complete_response(std::uint32_t system_bytes, const secsgem::secs2::Secs2Message& message);
    std::vector<std::string> expire_timeouts();
    std::size_t pending_count() const;

private:
    struct PendingRequest {
        std::shared_ptr<std::promise<secsgem::secs2::Secs2Message>> promise;
        std::chrono::steady_clock::time_point deadline;
        std::string summary;
    };

    mutable std::mutex mutex_;
    std::uint32_t next_system_bytes_{1};
    std::unordered_map<std::uint32_t, PendingRequest> pending_{};
};

}  // namespace secsgem::session
