#include "secsgem/infra/winsock_context.hpp"

#include <stdexcept>
#include <string>

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>

namespace secsgem::infra {

std::once_flag WinsockContext::init_flag_;

void WinsockContext::ensure_initialized() {
    std::call_once(init_flag_, []() {
        WSADATA data{};
        const int result = WSAStartup(MAKEWORD(2, 2), &data);
        if (result != 0) {
            throw std::runtime_error("WSAStartup failed with code: " + std::to_string(result));
        }
    });
}

}  // namespace secsgem::infra
