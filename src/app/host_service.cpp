#include "secsgem/app/host_service.hpp"

#include <chrono>
#include <exception>
#include <iomanip>
#include <sstream>
#include <stdexcept>

#include "secsgem/infra/logger.hpp"
#include "secsgem/secs2/secs2_codec.hpp"

namespace secsgem::app {
namespace {

constexpr const char* kDefaultHostMdln = "HOST";
constexpr const char* kDefaultHostSoftrev = "0.1.0";

std::chrono::milliseconds ms(int value) {
    return std::chrono::milliseconds(value);
}

std::uint16_t read_u16_be(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(bytes.at(offset)) << 8U) |
                                      static_cast<std::uint16_t>(bytes.at(offset + 1)));
}

std::uint32_t read_u32_be(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
    return (static_cast<std::uint32_t>(bytes.at(offset)) << 24U) |
           (static_cast<std::uint32_t>(bytes.at(offset + 1)) << 16U) |
           (static_cast<std::uint32_t>(bytes.at(offset + 2)) << 8U) |
           static_cast<std::uint32_t>(bytes.at(offset + 3));
}

std::string format_hex_bytes(const std::vector<std::uint8_t>& bytes) {
    std::ostringstream oss;
    oss << std::hex << std::uppercase << std::setfill('0');
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (i > 0) {
            oss << ' ';
        }
        oss << std::setw(2) << static_cast<unsigned int>(bytes[i]);
    }
    return oss.str();
}

std::optional<secsgem::hsms::HsmsHeader> decode_mhead_reference(
    const secsgem::secs2::Secs2Message& message) {
    if (message.stream != 9 || !message.root_item.has_value()) {
        return std::nullopt;
    }

    const auto& item = *message.root_item;
    if ((item.format() != secsgem::secs2::ItemFormat::binary &&
         item.format() != secsgem::secs2::ItemFormat::u1) ||
        item.byte_values().size() < 10U) {
        return std::nullopt;
    }

    const auto& bytes = item.byte_values();
    secsgem::hsms::HsmsHeader header;
    header.session_id = read_u16_be(bytes, 0);
    const std::uint8_t byte2 = bytes.at(2);
    const std::uint8_t byte3 = bytes.at(3);
    header.p_type = bytes.at(4);
    header.s_type = bytes.at(5);
    header.system_bytes = read_u32_be(bytes, 6);

    if (header.s_type == 0U && header.p_type == 0U) {
        header.w_bit = (byte2 & 0x80U) != 0U;
        header.stream = static_cast<std::uint8_t>(byte2 & 0x7FU);
        header.function = byte3;
    } else {
        header.control_status = byte3;
    }

    return header;
}

}  // namespace

HostService::HostService()
    : message_router_(transaction_manager_) {}

HostService::~HostService() {
    stop();
}

void HostService::init(const std::string& config_path) {
    init(secsgem::config::ConfigLoader::load(config_path));
}

void HostService::init(const secsgem::config::ConfigModel& config) {
    config_ = config;
    reconnect_policy_ = std::make_unique<secsgem::session::ReconnectPolicy>(config_.reconnect);
    configure_logging();
    wire_callbacks();
    message_router_.set_unsolicited_handler([](const secsgem::secs2::Secs2Message& message) {
        secsgem::infra::log_info("received unsolicited message: " + message.describe());
    });
    initialized_ = true;
}

void HostService::start() {
    if (!initialized_) {
        throw std::runtime_error("HostService not initialized");
    }
    if (running_) {
        return;
    }

    stop_requested_ = false;
    running_ = true;
    housekeeping_thread_ = std::thread(&HostService::housekeeping_loop, this);
}

void HostService::stop() {
    stop_requested_ = true;
    should_be_connected_ = false;
    control_timer_.cancel();
    connection_.close();

    if (housekeeping_thread_.joinable()) {
        housekeeping_thread_.join();
    }
    running_ = false;
}

bool HostService::connect() {
    if (!initialized_) {
        throw std::runtime_error("HostService not initialized");
    }
    should_be_connected_ = true;
    state_machine_.handle(secsgem::hsms::HsmsEvent::start);

    if (connection_.is_connected()) {
        return state_machine_.state() == secsgem::hsms::HsmsState::selected ||
               state_machine_.state() == secsgem::hsms::HsmsState::connected_not_selected;
    }

    if (!connection_.connect(config_.equipment.ip, config_.equipment.port)) {
        secsgem::infra::log_warn("tcp connect failed");
        schedule_reconnect();
        return false;
    }
    return true;
}

void HostService::disconnect() {
    should_be_connected_ = false;

    if (connection_.is_connected()) {
        secsgem::hsms::HsmsMessage separate;
        separate.header.session_id = 0;
        separate.header.p_type = 0;
        separate.header.s_type = static_cast<std::uint8_t>(secsgem::hsms::HsmsSType::separate_req);
        separate.header.system_bytes = transaction_manager_.allocate_system_bytes();
        send_hsms_message(separate);
        state_machine_.handle(secsgem::hsms::HsmsEvent::separate_sent_or_recv);
    }

    connection_.close();
}

bool HostService::select() {
    return send_control_message(secsgem::hsms::HsmsSType::select_req,
                                secsgem::hsms::HsmsSType::select_rsp);
}

bool HostService::deselect() {
    return send_control_message(secsgem::hsms::HsmsSType::deselect_req,
                                secsgem::hsms::HsmsSType::deselect_rsp);
}

bool HostService::linktest() {
    return send_control_message(secsgem::hsms::HsmsSType::linktest_req,
                                secsgem::hsms::HsmsSType::linktest_rsp);
}

secsgem::secs2::Secs2Message HostService::send_s1f1() {
    return send_request(secsgem::secs2::StandardMessages::build_s1f1(transaction_manager_.allocate_system_bytes()));
}

secsgem::secs2::Secs2Message HostService::send_s1f15() {
    return send_request(secsgem::secs2::StandardMessages::build_s1f15(transaction_manager_.allocate_system_bytes()));
}

secsgem::secs2::Secs2Message HostService::send_s1f17() {
    return send_request(secsgem::secs2::StandardMessages::build_s1f17(transaction_manager_.allocate_system_bytes()));
}

secsgem::secs2::Secs2Message HostService::send_s1f13(const std::string& mdln,
                                                     const std::string& softrev) {
    return send_request(secsgem::secs2::StandardMessages::build_s1f13(
        transaction_manager_.allocate_system_bytes(), mdln, softrev));
}

secsgem::secs2::Secs2Message HostService::send_s2f13(const std::vector<std::uint32_t>& ecids) {
    return send_request(secsgem::secs2::StandardMessages::build_s2f13(
        transaction_manager_.allocate_system_bytes(), ecids));
}

secsgem::secs2::Secs2Message HostService::send_s2f15(std::uint32_t ecid, const std::string& value) {
    return send_request(secsgem::secs2::StandardMessages::build_s2f15(
        transaction_manager_.allocate_system_bytes(),
        {{ecid, secsgem::secs2::infer_ascii_or_numeric(value)}}));
}

secsgem::secs2::Secs2Message HostService::send_s2f41(
    const std::string& rcmd,
    const std::vector<std::pair<std::string, std::string>>& params) {
    return send_request(secsgem::secs2::StandardMessages::build_s2f41(
        transaction_manager_.allocate_system_bytes(), rcmd, params));
}

std::string HostService::status_text() const {
    std::ostringstream oss;
    oss << "state=" << secsgem::hsms::to_string(state_machine_.state())
        << ", tcp=" << (connection_.is_connected() ? "connected" : "disconnected")
        << ", pending_tx=" << transaction_manager_.pending_count();
    return oss.str();
}

std::string HostService::last_transition_text() const {
    return state_machine_.last_transition();
}

secsgem::hsms::HsmsState HostService::state() const {
    return state_machine_.state();
}

bool HostService::is_connected() const {
    return connection_.is_connected();
}

bool HostService::is_running() const {
    return running_;
}

std::size_t HostService::pending_transaction_count() const {
    return transaction_manager_.pending_count();
}

const secsgem::config::ConfigModel& HostService::config() const {
    return config_;
}

void HostService::configure_logging() {
    secsgem::infra::Logger::instance().configure(
        secsgem::infra::parse_log_level(config_.logging.level),
        config_.logging.file,
        config_.logging.console,
        config_.logging.protocol_console);
}

void HostService::wire_callbacks() {
    connection_.set_on_connected([this]() {
        secsgem::infra::log_info("tcp connected");
        reconnect_attempt_ = 0;
        {
            std::lock_guard<std::mutex> lock(control_mutex_);
            next_reconnect_at_.reset();
        }
        state_machine_.handle(secsgem::hsms::HsmsEvent::tcp_connected);
        try {
            if (!select()) {
                secsgem::infra::log_warn("auto select failed");
            }
        } catch (const std::exception& ex) {
            secsgem::infra::log_error(std::string("auto select exception: ") + ex.what());
            connection_.close();
        }
    });

    connection_.set_on_disconnected([this]() {
        on_disconnected();
    });

    connection_.set_on_packet_received([this](const std::vector<std::uint8_t>& bytes) {
        try {
            on_packet(bytes);
        } catch (const std::exception& ex) {
            secsgem::infra::log_error(std::string("packet handling failed: ") + ex.what());
        } catch (...) {
            secsgem::infra::log_error("packet handling failed: unknown exception");
        }
    });
}

void HostService::on_packet(const std::vector<std::uint8_t>& bytes) {
    trace_tcp_frame("RX", bytes);
    const auto message = secsgem::hsms::HsmsCodec::decode(bytes);
    if (message.header.is_control_message()) {
        trace_hsms_message("RX", message);
        on_control_message(message);
    } else {
        const auto secs_message = secsgem::secs2::Secs2Codec::decode(message.payload, message.header);
        trace_hsms_message("RX", message, &secs_message);
        on_data_message(message.header, secs_message);
    }
}

void HostService::on_control_message(const secsgem::hsms::HsmsMessage& message) {
    const auto control_type = static_cast<secsgem::hsms::HsmsSType>(message.header.s_type);
    secsgem::infra::log_info("rx control " + message.header.describe());

    if (control_type == secsgem::hsms::HsmsSType::linktest_req) {
        secsgem::hsms::HsmsMessage response;
        response.header.session_id = message.header.session_id;
        response.header.p_type = 0;
        response.header.s_type = static_cast<std::uint8_t>(secsgem::hsms::HsmsSType::linktest_rsp);
        response.header.system_bytes = message.header.system_bytes;
        send_hsms_message(response);
        return;
    }

    if (control_type == secsgem::hsms::HsmsSType::separate_req) {
        state_machine_.handle(secsgem::hsms::HsmsEvent::separate_sent_or_recv);
        connection_.close();
        return;
    }

    std::shared_ptr<PendingControl> pending;
    {
        std::lock_guard<std::mutex> lock(control_mutex_);
        if (!pending_control_ || !pending_control_->active ||
            pending_control_->expected_s_type != message.header.s_type ||
            pending_control_->system_bytes != message.header.system_bytes) {
            return;
        }
        pending = pending_control_;
        pending_control_->active = false;
        pending_control_.reset();
    }
    control_timer_.cancel();

    const bool ok = message.header.control_status == 0U;
    pending->promise.set_value(ok);

    if (control_type == secsgem::hsms::HsmsSType::select_rsp) {
        state_machine_.handle(ok ? secsgem::hsms::HsmsEvent::select_rsp_ok
                                 : secsgem::hsms::HsmsEvent::select_rsp_fail_or_timeout);
    } else if (control_type == secsgem::hsms::HsmsSType::deselect_rsp) {
        if (ok) {
            state_machine_.handle(secsgem::hsms::HsmsEvent::deselect_rsp);
        }
    }
}

void HostService::on_data_message(const secsgem::hsms::HsmsHeader& header,
                                  const secsgem::secs2::Secs2Message& secs_message) {
    secsgem::infra::log_info("rx " + secs_message.describe());
    if (message_router_.try_complete_response(secs_message)) {
        return;
    }

    if (const auto referenced_header = decode_mhead_reference(secs_message);
        referenced_header.has_value()) {
        secsgem::infra::log_warn("stream 9 message " + secs_message.describe() +
                                 " references " + referenced_header->describe());
        if (transaction_manager_.complete_response(referenced_header->system_bytes, secs_message)) {
            return;
        }
    }

    if (const auto auto_reply = build_auto_reply(secs_message); auto_reply.has_value()) {
        if (!send_reply(header, *auto_reply)) {
            secsgem::infra::log_error("failed to send auto reply for " + secs_message.describe());
            connection_.close();
        }
        if (secs_message.stream == 5 && secs_message.function == 1) {
            message_router_.dispatch_unsolicited(secs_message);
        }
        return;
    }

    if (secs_message.wbit) {
        secsgem::infra::log_warn("no auto reply configured for " + secs_message.describe());
    }
    message_router_.dispatch_unsolicited(secs_message);
}

std::optional<secsgem::secs2::Secs2Message> HostService::build_auto_reply(
    const secsgem::secs2::Secs2Message& request) const {
    if (!request.wbit) {
        return std::nullopt;
    }

    if (request.stream == 1 && request.function == 1) {
        return secsgem::secs2::StandardMessages::build_s1f2(
            request.system_bytes,
            kDefaultHostMdln,
            kDefaultHostSoftrev);
    }
    if (request.stream == 1 && request.function == 13) {
        return secsgem::secs2::StandardMessages::build_s1f14(request.system_bytes);
    }
    if (request.stream == 5 && request.function == 1) {
        return secsgem::secs2::StandardMessages::build_s5f2(request.system_bytes);
    }

    return std::nullopt;
}

bool HostService::send_reply(const secsgem::hsms::HsmsHeader& request_header,
                             const secsgem::secs2::Secs2Message& response) {
    secsgem::hsms::HsmsMessage hsms_message;
    hsms_message.header.session_id = request_header.session_id;
    hsms_message.header.stream = response.stream;
    hsms_message.header.function = response.function;
    hsms_message.header.w_bit = response.wbit;
    hsms_message.header.p_type = 0;
    hsms_message.header.s_type = 0;
    hsms_message.header.system_bytes = response.system_bytes;
    hsms_message.payload = secsgem::secs2::Secs2Codec::encode(response);

    secsgem::infra::log_info("tx " + response.describe());
    return send_hsms_message(hsms_message, &response);
}

void HostService::trace_tcp_frame(const std::string& direction,
                                  const std::vector<std::uint8_t>& bytes) const {
    secsgem::infra::Logger::instance().log_tcp(
        direction + " len=" + std::to_string(bytes.size()) + " bytes=" + format_hex_bytes(bytes));
}

void HostService::trace_hsms_message(const std::string& direction,
                                     const secsgem::hsms::HsmsMessage& message,
                                     const secsgem::secs2::Secs2Message* secs_message) const {
    std::ostringstream oss;
    oss << direction << " " << message.header.describe()
        << " payload_len=" << message.payload.size();
    if (secs_message != nullptr) {
        oss << " | SECS " << secs_message->describe();
    }
    secsgem::infra::Logger::instance().log_hsms(oss.str());
}

bool HostService::send_hsms_message(const secsgem::hsms::HsmsMessage& message,
                                    const secsgem::secs2::Secs2Message* secs_message) {
    const auto bytes = secsgem::hsms::HsmsCodec::encode(message);
    trace_tcp_frame("TX", bytes);
    trace_hsms_message("TX", message, secs_message);
    return connection_.send_bytes(bytes);
}

void HostService::on_disconnected() {
    secsgem::infra::log_warn("tcp disconnected");
    state_machine_.handle(secsgem::hsms::HsmsEvent::tcp_disconnected);

    std::shared_ptr<PendingControl> pending;
    {
        std::lock_guard<std::mutex> lock(control_mutex_);
        if (pending_control_ && pending_control_->active) {
            pending = pending_control_;
            pending_control_->active = false;
            pending_control_.reset();
        }
    }
    if (pending) {
        control_timer_.cancel();
        pending->promise.set_value(false);
    }

    if (should_be_connected_) {
        schedule_reconnect();
    }
}

void HostService::housekeeping_loop() {
    while (!stop_requested_) {
        for (const auto& summary : transaction_manager_.expire_timeouts()) {
            secsgem::infra::log_warn("transaction timeout: " + summary);
        }

        bool should_reconnect = false;
        {
            std::lock_guard<std::mutex> lock(control_mutex_);
            should_reconnect = should_be_connected_ && !connection_.is_connected() &&
                               next_reconnect_at_.has_value() &&
                               next_reconnect_at_.value() <= std::chrono::steady_clock::now();
        }

        if (should_reconnect) {
            secsgem::infra::log_info("attempting reconnect");
            connect();
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

void HostService::schedule_reconnect() {
    if (!config_.reconnect.enabled || !should_be_connected_) {
        return;
    }

    const auto delay = reconnect_policy_->delay_for_attempt(reconnect_attempt_++);
    {
        std::lock_guard<std::mutex> lock(control_mutex_);
        next_reconnect_at_ = std::chrono::steady_clock::now() + delay;
    }
    state_machine_.handle(secsgem::hsms::HsmsEvent::tcp_connect_fail);
    secsgem::infra::log_info("scheduled reconnect in " + std::to_string(delay.count()) + " ms");
}

bool HostService::send_control_message(secsgem::hsms::HsmsSType request_type,
                                       secsgem::hsms::HsmsSType response_type) {
    if (!connection_.is_connected()) {
        return false;
    }

    auto pending = std::make_shared<PendingControl>();
    pending->expected_s_type = static_cast<std::uint8_t>(response_type);
    pending->system_bytes = transaction_manager_.allocate_system_bytes();
    pending->active = true;
    pending->name = secsgem::hsms::to_string(request_type);
    auto future = pending->promise.get_future();

    {
        std::lock_guard<std::mutex> lock(control_mutex_);
        if (pending_control_ && pending_control_->active) {
            throw std::runtime_error("another control transaction is active");
        }
        pending_control_ = pending;
    }

    if (request_type == secsgem::hsms::HsmsSType::select_req) {
        state_machine_.handle(secsgem::hsms::HsmsEvent::select_req_sent);
    } else if (request_type == secsgem::hsms::HsmsSType::deselect_req) {
        state_machine_.handle(secsgem::hsms::HsmsEvent::deselect_req_sent);
    } else if (request_type == secsgem::hsms::HsmsSType::linktest_req) {
        state_machine_.handle(secsgem::hsms::HsmsEvent::linktest_timer);
    }

    control_timer_.start(ms(config_.timeouts.t6_ms), [this, response_type, system_bytes = pending->system_bytes]() {
        std::shared_ptr<PendingControl> pending_timeout;
        {
            std::lock_guard<std::mutex> lock(control_mutex_);
            if (!pending_control_ || !pending_control_->active ||
                pending_control_->expected_s_type != static_cast<std::uint8_t>(response_type) ||
                pending_control_->system_bytes != system_bytes) {
                return;
            }
            pending_timeout = pending_control_;
            pending_control_->active = false;
            pending_control_.reset();
        }

        pending_timeout->promise.set_value(false);
        secsgem::infra::log_warn("control timeout for " + secsgem::hsms::to_string(response_type));

        if (response_type == secsgem::hsms::HsmsSType::select_rsp) {
            state_machine_.handle(secsgem::hsms::HsmsEvent::select_rsp_fail_or_timeout);
        } else if (response_type == secsgem::hsms::HsmsSType::linktest_rsp) {
            state_machine_.handle(secsgem::hsms::HsmsEvent::linktest_rsp_timeout);
        } else {
            state_machine_.handle(secsgem::hsms::HsmsEvent::separate_sent_or_recv);
        }
        connection_.close();
    });

    secsgem::hsms::HsmsMessage request;
    request.header.session_id = 0;
    request.header.p_type = 0;
    request.header.s_type = static_cast<std::uint8_t>(request_type);
    request.header.system_bytes = pending->system_bytes;
    secsgem::infra::log_info("tx control " + request.header.describe());

    if (!send_hsms_message(request)) {
        control_timer_.cancel();
        {
            std::lock_guard<std::mutex> lock(control_mutex_);
            pending_control_.reset();
        }
        pending->promise.set_value(false);
        connection_.close();
    }

    return future.get();
}

secsgem::secs2::Secs2Message HostService::send_request(const secsgem::secs2::Secs2Message& message) {
    if (state_machine_.state() != secsgem::hsms::HsmsState::selected) {
        throw std::runtime_error("session is not selected");
    }

    auto future = transaction_manager_.register_request(
        message.system_bytes,
        ms(config_.timeouts.t3_ms),
        "S" + std::to_string(message.stream) + "F" + std::to_string(message.function));

    secsgem::hsms::HsmsMessage hsms_message;
    hsms_message.header.session_id = config_.secsgem.device_id;
    hsms_message.header.stream = message.stream;
    hsms_message.header.function = message.function;
    hsms_message.header.w_bit = message.wbit;
    hsms_message.header.p_type = 0;
    hsms_message.header.s_type = 0;
    hsms_message.header.system_bytes = message.system_bytes;
    hsms_message.payload = secsgem::secs2::Secs2Codec::encode(message);

    secsgem::infra::log_info("tx " + message.describe());
    if (!send_hsms_message(hsms_message, &message)) {
        connection_.close();
        throw std::runtime_error("failed to send request");
    }

    return future.get();
}

}  // namespace secsgem::app
