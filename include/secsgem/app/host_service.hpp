#pragma once

#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "secsgem/config/config_loader.hpp"
#include "secsgem/hsms/hsms_codec.hpp"
#include "secsgem/hsms/hsms_connection.hpp"
#include "secsgem/hsms/hsms_state_machine.hpp"
#include "secsgem/hsms/hsms_timer.hpp"
#include "secsgem/secs2/standard_messages.hpp"
#include "secsgem/session/message_router.hpp"
#include "secsgem/session/reconnect_policy.hpp"
#include "secsgem/session/transaction_manager.hpp"

namespace secsgem::app {

class HostService {
public:
    HostService();
    ~HostService();

    void init(const std::string& config_path);
    void init(const secsgem::config::ConfigModel& config);
    void start();
    void stop();

    bool connect();
    void disconnect();
    bool select();
    bool deselect();
    bool linktest();

    secsgem::secs2::Secs2Message send_s1f1();
    secsgem::secs2::Secs2Message send_s1f15();
    secsgem::secs2::Secs2Message send_s1f17();
    secsgem::secs2::Secs2Message send_s1f13(const std::string& mdln = {},
                                            const std::string& softrev = {});
    secsgem::secs2::Secs2Message send_s2f13(const std::vector<std::uint32_t>& ecids);
    secsgem::secs2::Secs2Message send_s2f15(std::uint32_t ecid, const std::string& value);
    secsgem::secs2::Secs2Message send_s2f41(
        const std::string& rcmd,
        const std::vector<std::pair<std::string, std::string>>& params);

    std::string status_text() const;
    std::string last_transition_text() const;
    secsgem::hsms::HsmsState state() const;
    bool is_connected() const;
    bool is_running() const;
    std::size_t pending_transaction_count() const;
    const secsgem::config::ConfigModel& config() const;

private:
    struct PendingControl {
        std::uint8_t expected_s_type{0};
        std::uint32_t system_bytes{0};
        std::promise<bool> promise{};
        bool active{false};
        std::string name{};
    };

    void configure_logging();
    void wire_callbacks();
    void on_packet(const std::vector<std::uint8_t>& bytes);
    void on_control_message(const secsgem::hsms::HsmsMessage& message);
    void on_data_message(const secsgem::hsms::HsmsHeader& header,
                         const secsgem::secs2::Secs2Message& message);
    std::optional<secsgem::secs2::Secs2Message> build_auto_reply(
        const secsgem::secs2::Secs2Message& request) const;
    bool send_reply(const secsgem::hsms::HsmsHeader& request_header,
                    const secsgem::secs2::Secs2Message& response);
    void on_disconnected();
    void housekeeping_loop();
    void schedule_reconnect();
    void trace_tcp_frame(const std::string& direction, const std::vector<std::uint8_t>& bytes) const;
    void trace_hsms_message(const std::string& direction,
                            const secsgem::hsms::HsmsMessage& message,
                            const secsgem::secs2::Secs2Message* secs_message = nullptr) const;
    bool send_hsms_message(const secsgem::hsms::HsmsMessage& message,
                           const secsgem::secs2::Secs2Message* secs_message = nullptr);
    bool send_control_message(secsgem::hsms::HsmsSType request_type,
                              secsgem::hsms::HsmsSType response_type);
    secsgem::secs2::Secs2Message send_request(const secsgem::secs2::Secs2Message& message);

    secsgem::config::ConfigModel config_{};
    secsgem::hsms::HsmsConnection connection_{};
    secsgem::hsms::HsmsStateMachine state_machine_{};
    secsgem::hsms::HsmsTimer control_timer_{};
    secsgem::session::TransactionManager transaction_manager_{};
    secsgem::session::MessageRouter message_router_;
    std::unique_ptr<secsgem::session::ReconnectPolicy> reconnect_policy_{};

    mutable std::mutex control_mutex_;
    std::shared_ptr<PendingControl> pending_control_{};

    std::atomic<bool> initialized_{false};
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_requested_{false};
    std::atomic<bool> should_be_connected_{false};
    std::thread housekeeping_thread_;
    int reconnect_attempt_{0};
    std::optional<std::chrono::steady_clock::time_point> next_reconnect_at_{};
};

}  // namespace secsgem::app
