#pragma once

#include <string>

#include "secsgem/app/host_service.hpp"

namespace secsgem::app {

class CommandDispatcher {
public:
    explicit CommandDispatcher(HostService& host_service);

    bool dispatch(const std::string& line);
    static std::string help_text();

private:
    HostService& host_service_;
};

}  // namespace secsgem::app
