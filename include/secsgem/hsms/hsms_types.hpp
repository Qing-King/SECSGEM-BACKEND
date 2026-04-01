#pragma once

#include <cstdint>
#include <string>

namespace secsgem::hsms {

enum class HsmsState {
    disconnected,
    connecting,
    connected_not_selected,
    selecting,
    selected,
    deselecting,
    separating,
    reconnect_wait
};

enum class HsmsEvent {
    start,
    tcp_connected,
    tcp_connect_fail,
    select_req_sent,
    select_rsp_ok,
    select_rsp_fail_or_timeout,
    linktest_timer,
    linktest_rsp_timeout,
    deselect_req_sent,
    deselect_rsp,
    separate_sent_or_recv,
    tcp_disconnected,
    stop
};

enum class HsmsSType : std::uint8_t {
    data_message = 0,
    select_req = 1,
    select_rsp = 2,
    deselect_req = 3,
    deselect_rsp = 4,
    linktest_req = 5,
    linktest_rsp = 6,
    reject_req = 7,
    separate_req = 9
};

std::string to_string(HsmsState state);
std::string to_string(HsmsEvent event);
std::string to_string(HsmsSType type);

}  // namespace secsgem::hsms
