#pragma once

#include <functional>

#include "secsgem/secs2/secs2_message.hpp"
#include "secsgem/session/transaction_manager.hpp"

namespace secsgem::session {

class MessageRouter {
public:
    using UnsolicitedHandler = std::function<void(const secsgem::secs2::Secs2Message&)>;

    explicit MessageRouter(TransactionManager& transaction_manager);

    bool route(const secsgem::secs2::Secs2Message& message);
    void set_unsolicited_handler(UnsolicitedHandler handler);

private:
    TransactionManager& transaction_manager_;
    UnsolicitedHandler unsolicited_handler_{};
};

}  // namespace secsgem::session
