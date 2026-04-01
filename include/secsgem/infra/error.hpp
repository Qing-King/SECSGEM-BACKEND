#pragma once

#include <stdexcept>
#include <string>

namespace secsgem::infra {

class SecsGemError : public std::runtime_error {
public:
    explicit SecsGemError(std::string message)
        : std::runtime_error(std::move(message)) {}
};

}  // namespace secsgem::infra
