#pragma once

#include <mutex>
#include <string>

#include "secsgem/hsms/hsms_types.hpp"

namespace secsgem::hsms {

class HsmsStateMachine {
public:
    HsmsStateMachine() = default;

    HsmsState handle(HsmsEvent event);
    HsmsState state() const;
    std::string last_transition() const;

private:
    void transition_to(HsmsState next_state, HsmsEvent event);

    mutable std::mutex mutex_;
    HsmsState state_{HsmsState::disconnected};
    std::string last_transition_{};
};

}  // namespace secsgem::hsms
