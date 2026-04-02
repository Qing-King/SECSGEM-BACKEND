#include "secsgem/session/message_router.hpp"

namespace secsgem::session {

MessageRouter::MessageRouter(TransactionManager& transaction_manager)
    : transaction_manager_(transaction_manager) {}

bool MessageRouter::try_complete_response(const secsgem::secs2::Secs2Message& message) {
    return transaction_manager_.complete_response(message.system_bytes, message);
}

void MessageRouter::dispatch_unsolicited(const secsgem::secs2::Secs2Message& message) const {
    if (unsolicited_handler_) {
        unsolicited_handler_(message);
    }
}

bool MessageRouter::route(const secsgem::secs2::Secs2Message& message) {
    if (try_complete_response(message)) {
        return true;
    }

    dispatch_unsolicited(message);
    return false;
}

void MessageRouter::set_unsolicited_handler(UnsolicitedHandler handler) {
    unsolicited_handler_ = std::move(handler);
}

}  // namespace secsgem::session
