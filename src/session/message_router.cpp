#include "secsgem/session/message_router.hpp"

namespace secsgem::session {

MessageRouter::MessageRouter(TransactionManager& transaction_manager)
    : transaction_manager_(transaction_manager) {}

bool MessageRouter::route(const secsgem::secs2::Secs2Message& message) {
    if (transaction_manager_.complete_response(message.system_bytes, message)) {
        return true;
    }

    if (unsolicited_handler_) {
        unsolicited_handler_(message);
    }
    return false;
}

void MessageRouter::set_unsolicited_handler(UnsolicitedHandler handler) {
    unsolicited_handler_ = std::move(handler);
}

}  // namespace secsgem::session
