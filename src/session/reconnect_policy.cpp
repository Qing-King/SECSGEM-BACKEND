#include "secsgem/session/reconnect_policy.hpp"

#include <algorithm>
#include <cmath>

namespace secsgem::session {

ReconnectPolicy::ReconnectPolicy(const secsgem::config::ReconnectConfig& config)
    : config_(config) {}

std::chrono::milliseconds ReconnectPolicy::delay_for_attempt(int attempt) const {
    const double factor = std::pow(config_.backoff_factor, std::max(attempt, 0));
    const double raw = static_cast<double>(config_.initial_delay_ms) * factor;
    const auto bounded = std::min(static_cast<int>(raw), config_.max_delay_ms);
    return std::chrono::milliseconds(bounded);
}

}  // namespace secsgem::session
