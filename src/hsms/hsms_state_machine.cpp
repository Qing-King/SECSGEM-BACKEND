#include "secsgem/hsms/hsms_state_machine.hpp"

#include <sstream>

namespace secsgem::hsms {

HsmsState HsmsStateMachine::handle(HsmsEvent event) {
    std::lock_guard<std::mutex> lock(mutex_);
    HsmsState next_state = state_;

    switch (event) {
    case HsmsEvent::start:
        next_state = HsmsState::connecting;
        break;
    case HsmsEvent::tcp_connected:
        next_state = HsmsState::connected_not_selected;
        break;
    case HsmsEvent::tcp_connect_fail:
        next_state = HsmsState::reconnect_wait;
        break;
    case HsmsEvent::select_req_sent:
        next_state = HsmsState::selecting;
        break;
    case HsmsEvent::select_rsp_ok:
        next_state = HsmsState::selected;
        break;
    case HsmsEvent::select_rsp_fail_or_timeout:
        next_state = HsmsState::separating;
        break;
    case HsmsEvent::linktest_timer:
        next_state = HsmsState::selected;
        break;
    case HsmsEvent::linktest_rsp_timeout:
        next_state = HsmsState::separating;
        break;
    case HsmsEvent::deselect_req_sent:
        next_state = HsmsState::deselecting;
        break;
    case HsmsEvent::deselect_rsp:
        next_state = HsmsState::connected_not_selected;
        break;
    case HsmsEvent::separate_sent_or_recv:
        next_state = HsmsState::separating;
        break;
    case HsmsEvent::tcp_disconnected:
        next_state = HsmsState::disconnected;
        break;
    case HsmsEvent::stop:
        next_state = HsmsState::disconnected;
        break;
    }

    transition_to(next_state, event);
    return state_;
}

HsmsState HsmsStateMachine::state() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
}

std::string HsmsStateMachine::last_transition() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_transition_;
}

void HsmsStateMachine::transition_to(HsmsState next_state, HsmsEvent event) {
    std::ostringstream oss;
    oss << to_string(state_) << " --" << to_string(event) << "--> " << to_string(next_state);
    last_transition_ = oss.str();
    state_ = next_state;
}

}  // namespace secsgem::hsms
