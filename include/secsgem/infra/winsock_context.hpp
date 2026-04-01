#pragma once

#include <mutex>

namespace secsgem::infra {

class WinsockContext {
public:
    static void ensure_initialized();

private:
    static std::once_flag init_flag_;
};

}  // namespace secsgem::infra
