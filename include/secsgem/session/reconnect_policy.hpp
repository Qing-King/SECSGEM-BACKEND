#pragma once

#include <chrono>

#include "secsgem/config/config_model.hpp"

namespace secsgem::session {

class ReconnectPolicy {
public:
    explicit ReconnectPolicy(const secsgem::config::ReconnectConfig& config);

    std::chrono::milliseconds delay_for_attempt(int attempt) const;

private:
    secsgem::config::ReconnectConfig config_;
};

}  // namespace secsgem::session
