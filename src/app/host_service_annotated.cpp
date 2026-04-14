// host_service_annotated.cpp
//
// 这个文件是 HostService 的“阅读版 + 详注版”副本。
// 它被包在 #if 0 中，即使将来有人误把它加进构建，也不会产生重复符号。
//
// 建议阅读顺序：
// 1. init / start / stop
// 2. connect / select / send_request
// 3. wire_callbacks / on_packet
// 4. on_control_message / on_data_message
// 5. housekeeping_loop / schedule_reconnect

#if 0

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

// 当设备通过 S1F1/S1F2 或 S1F13/S1F14 询问“你是谁”时，
// Host 默认回报的身份信息。
constexpr const char* kDefaultHostMdln = "HOST";
constexpr const char* kDefaultHostSoftrev = "0.1.0";

// 一个小工具函数，减少 std::chrono::milliseconds(...) 的重复书写。
std::chrono::milliseconds ms(int value) {
    return std::chrono::milliseconds(value);
}

// 从字节数组中读取大端序 16 位整数。
// 主要用于解析 stream 9 消息里嵌入的 10 字节 MHEAD 引用。
std::uint16_t read_u16_be(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(bytes.at(offset)) << 8U) |
                                      static_cast<std::uint16_t>(bytes.at(offset + 1)));
}

// 从字节数组中读取大端序 32 位整数。
std::uint32_t read_u32_be(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
    return (static_cast<std::uint32_t>(bytes.at(offset)) << 24U) |
           (static_cast<std::uint32_t>(bytes.at(offset + 1)) << 16U) |
           (static_cast<std::uint32_t>(bytes.at(offset + 2)) << 8U) |
           static_cast<std::uint32_t>(bytes.at(offset + 3));
}

// 把原始字节转成 "AA BB CC" 这种可打印的十六进制字符串，
// 主要用于 TCP trace 日志。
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

// 某些 stream 9 错误消息的 body 中，会带一份“出错报文头部”的副本，
// 这个副本通常是一个 10 字节的 MHEAD 二进制块。
// 这里的作用就是：尽量把那 10 个字节重新解释成一个 HsmsHeader。
//
// HostService 为什么需要这个能力：
// - 普通请求/响应，是靠 system bytes 直接匹配的。
// - 但 stream 9 是“关于之前某条消息的错误报告”，不是那条消息本身的正常响应。
// - 所以需要先把它引用的原始头解出来，拿到原始 system bytes，
//   再去唤醒当时那个仍在等待中的请求。
std::optional<secsgem::hsms::HsmsHeader> decode_mhead_reference(
    const secsgem::secs2::Secs2Message& message) {
    // 只有 stream 9 才按“错误引用消息”处理，并且 body 必须存在。
    if (message.stream != 9 || !message.root_item.has_value()) {
        return std::nullopt;
    }

    const auto& item = *message.root_item;

    // 这里约定 MHEAD 以 binary / U1 的形式承载，
    // 并且长度至少要有 10 字节：
    // 2 字节 session id + 1 + 1 + 1 + 1 + 4 字节 system bytes。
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

    // 如果 p_type == 0 且 s_type == 0，说明引用的是一条普通 data message。
    // 这时 byte2 / byte3 表示 stream、function 和 w-bit。
    if (header.s_type == 0U && header.p_type == 0U) {
        header.w_bit = (byte2 & 0x80U) != 0U;
        header.stream = static_cast<std::uint8_t>(byte2 & 0x7FU);
        header.function = byte3;
    } else {
        // 否则说明它引用的是 control message，此时 byte3 表示 control status。
        header.control_status = byte3;
    }

    return header;
}

}  // namespace

// MessageRouter 构造时需要拿到 TransactionManager 的引用，
// 所以在 HostService 的初始化列表里把两者绑定起来。
HostService::HostService()
    : message_router_(transaction_manager_) {}

HostService::~HostService() {
    // 析构时确保后台线程、定时器、网络连接都停干净。
    stop();
}

// 便捷重载：先从配置文件里 load，再复用真正的 init(config)。
void HostService::init(const std::string& config_path) {
    init(secsgem::config::ConfigLoader::load(config_path));
}

// 真正的初始化入口，主要做五件事：
// 1. 保存配置
// 2. 创建重连策略对象
// 3. 初始化日志
// 4. 注册网络回调
// 5. 设置“未匹配消息”的默认处理方式
void HostService::init(const secsgem::config::ConfigModel& config) {
    config_ = config;
    reconnect_policy_ = std::make_unique<secsgem::session::ReconnectPolicy>(config_.reconnect);
    configure_logging();
    wire_callbacks();

    // unsolicited message 指的是：
    // 收到了一条 SECS 消息，但它并不是某个正在等待中的请求的响应。
    //
    // 这个 demo 里的默认处理方式很简单：只打印日志。
    message_router_.set_unsolicited_handler([](const secsgem::secs2::Secs2Message& message) {
        secsgem::infra::log_info("received unsolicited message: " + message.describe());
    });

    initialized_ = true;
}

// start() 的职责只是启动后台 housekeeping 线程。
// 它本身不会主动连设备；真正触发 TCP 建连的是 connect()。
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

// stop() 的停机顺序：
// 1. 通知后台线程退出
// 2. 关闭“保持连接”的意图，避免自动重连
// 3. 取消当前 control timer
// 4. 关闭 TCP 连接
// 5. 等待 housekeeping 线程结束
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

// 用户层 connect() 的职责：
// - 记录“我希望这个服务保持连接”
// - 把状态机推进到 CONNECTING
// - 尝试建立 TCP
// - 如果失败，则按重连策略安排下一次重试
//
// 这里要特别注意：
// TCP connect 成功，不等于 HSMS session 已经 SELECTED。
// 真正进入 SELECTED，要等连接建立后的回调里自动发 SELECT_REQ，
// 并收到 SELECT_RSP。
bool HostService::connect() {
    if (!initialized_) {
        throw std::runtime_error("HostService not initialized");
    }
    should_be_connected_ = true;
    state_machine_.handle(secsgem::hsms::HsmsEvent::start);

    // 如果 TCP 已经连着，就只返回当前会话状态是否可用。
    if (connection_.is_connected()) {
        return state_machine_.state() == secsgem::hsms::HsmsState::selected ||
               state_machine_.state() == secsgem::hsms::HsmsState::connected_not_selected;
    }

    // HsmsConnection 只负责建立 TCP；协议层 select 在后续回调中处理。
    if (!connection_.connect(config_.equipment.ip, config_.equipment.port)) {
        secsgem::infra::log_warn("tcp connect failed");
        schedule_reconnect();
        return false;
    }
    return true;
}

// disconnect() 的逻辑：
// - 先关闭“自动保持连接”的意图
// - 如果当前还连着，就先发一个 HSMS Separate Request
// - 然后真正关闭 TCP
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

// 下面三个接口都只是对“通用 control message 发送流程”的薄封装。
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

// send_sXFY 这一组接口本质上都在做：
// “构造标准消息 + 交给 send_request()”
//
// 真正负责请求-响应等待、事务登记、发包、收响应的是 send_request()。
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

// 生成一个简要状态文本，供 CLI / Web 展示。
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

// 日志初始化统一放在这里，避免调用处散落多个日志配置逻辑。
void HostService::configure_logging() {
    secsgem::infra::Logger::instance().configure(
        secsgem::infra::parse_log_level(config_.logging.level),
        config_.logging.file,
        config_.logging.console,
        config_.logging.protocol_console);
}

// 这个函数是 HostService 最关键的“粘合点”之一。
// 它定义了：网络层发生事件时，业务层要做什么。
void HostService::wire_callbacks() {
    connection_.set_on_connected([this]() {
        secsgem::infra::log_info("tcp connected");

        // 这次连接成功了，所以清空重连计数和下一次重连时间。
        reconnect_attempt_ = 0;
        {
            std::lock_guard<std::mutex> lock(control_mutex_);
            next_reconnect_at_.reset();
        }

        // TCP 已建立，状态机从 CONNECTING 进入 CONNECTED_NOT_SELECTED。
        state_machine_.handle(secsgem::hsms::HsmsEvent::tcp_connected);

        // 这个 demo 里，TCP 建立后会自动发 SELECT_REQ。
        // 如果 auto select 失败，则记日志；严重异常则直接断开。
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

    // 原始 TCP 帧先进入这里；随后 on_packet() 再判断这是
    // HSMS control message 还是 data message，并继续分发。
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

// 收包总入口：
// 原始字节 -> HSMS 解码 -> 判断控制帧 / 数据帧 -> 继续处理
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

// 处理 HSMS control message，比如：
// - LINKTEST_REQ / LINKTEST_RSP
// - SELECT_RSP
// - DESELECT_RSP
// - SEPARATE_REQ
void HostService::on_control_message(const secsgem::hsms::HsmsMessage& message) {
    const auto control_type = static_cast<secsgem::hsms::HsmsSType>(message.header.s_type);
    secsgem::infra::log_info("rx control " + message.header.describe());

    // 对端发来 LINKTEST_REQ，立即回一个 LINKTEST_RSP。
    if (control_type == secsgem::hsms::HsmsSType::linktest_req) {
        secsgem::hsms::HsmsMessage response;
        response.header.session_id = message.header.session_id;
        response.header.p_type = 0;
        response.header.s_type = static_cast<std::uint8_t>(secsgem::hsms::HsmsSType::linktest_rsp);
        response.header.system_bytes = message.header.system_bytes;
        send_hsms_message(response);
        return;
    }

    // 对端主动要求分离，则推进状态机并关闭 TCP。
    if (control_type == secsgem::hsms::HsmsSType::separate_req) {
        state_machine_.handle(secsgem::hsms::HsmsEvent::separate_sent_or_recv);
        connection_.close();
        return;
    }

    // 对于 SELECT_RSP / DESELECT_RSP / LINKTEST_RSP 这类“控制响应”，
    // 需要与当前唯一的 PendingControl 进行匹配。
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

    // 已经收到了 control 响应，所以 T6 定时器可以停掉。
    control_timer_.cancel();

    // HSMS control status 为 0，通常表示成功。
    const bool ok = message.header.control_status == 0U;
    pending->promise.set_value(ok);

    // 根据响应类型和结果，推进 HSMS 状态机。
    if (control_type == secsgem::hsms::HsmsSType::select_rsp) {
        state_machine_.handle(ok ? secsgem::hsms::HsmsEvent::select_rsp_ok
                                 : secsgem::hsms::HsmsEvent::select_rsp_fail_or_timeout);
    } else if (control_type == secsgem::hsms::HsmsSType::deselect_rsp) {
        if (ok) {
            state_machine_.handle(secsgem::hsms::HsmsEvent::deselect_rsp);
        }
    }
}

// 处理 SECS data message。
//
// 顺序很重要：
// 1. 先尝试把它作为某个 pending request 的正常响应来完成事务。
// 2. 如果它是 stream 9 错误消息，再尝试用它引用的原头去完成之前的事务。
// 3. 如果它需要自动应答，就自动回复。
// 4. 否则把它当作 unsolicited message。
void HostService::on_data_message(const secsgem::hsms::HsmsHeader& header,
                                  const secsgem::secs2::Secs2Message& secs_message) {
    secsgem::infra::log_info("rx " + secs_message.describe());

    // 快速路径：普通请求-响应，直接按 system bytes 完成。
    if (message_router_.try_complete_response(secs_message)) {
        return;
    }

    // 特殊路径：stream 9 错误消息会引用另一条出错的报文头。
    // 如果那条被引用的报文正好是我们还在等待的请求，就用这个 stream 9
    // 消息去完成它，避免一直等到 T3 超时。
    if (const auto referenced_header = decode_mhead_reference(secs_message);
        referenced_header.has_value()) {
        secsgem::infra::log_warn("stream 9 message " + secs_message.describe() +
                                 " references " + referenced_header->describe());
        if (transaction_manager_.complete_response(referenced_header->system_bytes, secs_message)) {
            return;
        }
    }

    // 设备主动发来的消息，如果当前 demo 支持自动回复，就在这里回。
    if (const auto auto_reply = build_auto_reply(secs_message); auto_reply.has_value()) {
        if (!send_reply(header, *auto_reply)) {
            secsgem::infra::log_error("failed to send auto reply for " + secs_message.describe());
            connection_.close();
        }

        // S5F1 比较特殊：
        // 虽然 Host 会自动回 S5F2，但原始报警上报本身仍然希望作为
        // unsolicited message 留给上层看到。
        if (secs_message.stream == 5 && secs_message.function == 1) {
            message_router_.dispatch_unsolicited(secs_message);
        }
        return;
    }

    // 如果 W-bit 置位，表示对端期待回复；但当前 demo 没配置这条自动回复规则。
    if (secs_message.wbit) {
        secsgem::infra::log_warn("no auto reply configured for " + secs_message.describe());
    }

    // 兜底：当作 unsolicited message 交出去。
    message_router_.dispatch_unsolicited(secs_message);
}

// 决定 Host 是否应当对某条设备来报自动应答。
//
// 当前 demo 内建三条规则：
// - S1F1  -> S1F2
// - S1F13 -> S1F14
// - S5F1  -> S5F2
std::optional<secsgem::secs2::Secs2Message> HostService::build_auto_reply(
    const secsgem::secs2::Secs2Message& request) const {
    // 没有 W-bit，就表示“这条消息不要求回复”，因此不自动应答。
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

// 构造并发送一条“数据消息类型的回复”。
//
// 注意几个字段的来源：
// - session_id 要继承原始请求
// - system_bytes 要继承这一对请求/响应的上下文
// - payload 则是把 SECS-II body 编码后的结果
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

// TCP trace 是最低层的链路日志：
// 它记录真正发出去 / 收进来的原始字节。
void HostService::trace_tcp_frame(const std::string& direction,
                                  const std::vector<std::uint8_t>& bytes) const {
    secsgem::infra::Logger::instance().log_tcp(
        direction + " len=" + std::to_string(bytes.size()) + " bytes=" + format_hex_bytes(bytes));
}

// HSMS trace 比 TCP trace 更高一层：
// 它记录已经解码过的 HSMS 头，如果有 SECS 消息，也顺便打印出来。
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

// 统一的底层发送辅助函数：
// 1. 先把 HsmsMessage 编码成字节
// 2. 记 TCP / HSMS trace
// 3. 交给 HsmsConnection 真正发出去
bool HostService::send_hsms_message(const secsgem::hsms::HsmsMessage& message,
                                    const secsgem::secs2::Secs2Message* secs_message) {
    const auto bytes = secsgem::hsms::HsmsCodec::encode(message);
    trace_tcp_frame("TX", bytes);
    trace_hsms_message("TX", message, secs_message);
    return connection_.send_bytes(bytes);
}

// 当 HsmsConnection 发现 TCP 断开或被主动关闭时，会回调到这里。
void HostService::on_disconnected() {
    secsgem::infra::log_warn("tcp disconnected");
    state_machine_.handle(secsgem::hsms::HsmsEvent::tcp_disconnected);

    // 如果此时还有一个 control transaction 正在等待
    // SELECT_RSP / LINKTEST_RSP / DESELECT_RSP，
    // 需要立刻把它失败掉，避免调用方一直阻塞。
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

    // 如果服务仍然希望“保持连接”，则安排自动重连。
    if (should_be_connected_) {
        schedule_reconnect();
    }
}

// 后台 housekeeping 线程的职责：
// - 清理超时的普通 SECS 事务
// - 检查是否到了该重连的时间点
// - 如果到了，就再次调用 connect()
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

        // 这个 demo 采用轮询式 housekeeping，每 100ms 检查一次。
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

// 根据指数退避策略计算下一次重连时间。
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

// 通用 HSMS control message 发送流程。
//
// 被下面三类操作复用：
// - SELECT_REQ / SELECT_RSP
// - DESELECT_REQ / DESELECT_RSP
// - LINKTEST_REQ / LINKTEST_RSP
//
// 高层流程：
// 1. 创建 PendingControl，记录期待的响应类型和 system bytes。
// 2. 按发送的控制消息推进状态机。
// 3. 启动 T6 定时器，等待控制响应。
// 4. 发 control frame。
// 5. 用 future.get() 同步等待结果。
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

    // 把“发起控制消息”这件事记录进 HSMS 状态机。
    if (request_type == secsgem::hsms::HsmsSType::select_req) {
        state_machine_.handle(secsgem::hsms::HsmsEvent::select_req_sent);
    } else if (request_type == secsgem::hsms::HsmsSType::deselect_req) {
        state_machine_.handle(secsgem::hsms::HsmsEvent::deselect_req_sent);
    } else if (request_type == secsgem::hsms::HsmsSType::linktest_req) {
        state_machine_.handle(secsgem::hsms::HsmsEvent::linktest_timer);
    }

    // 启动 T6 定时器，等 control 响应。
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

        // 控制超时意味着会话已经不健康，因此这里的 demo 直接关闭 TCP。
        if (response_type == secsgem::hsms::HsmsSType::select_rsp) {
            state_machine_.handle(secsgem::hsms::HsmsEvent::select_rsp_fail_or_timeout);
        } else if (response_type == secsgem::hsms::HsmsSType::linktest_rsp) {
            state_machine_.handle(secsgem::hsms::HsmsEvent::linktest_rsp_timeout);
        } else {
            state_machine_.handle(secsgem::hsms::HsmsEvent::separate_sent_or_recv);
        }
        connection_.close();
    });

    // 组装一条裸的 HSMS control frame。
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

// 通用 SECS data request / response 流程。
//
// 高层流程：
// 1. 只有在 session 已经 SELECTED 的时候才允许发送。
// 2. 向 TransactionManager 登记一个 pending transaction，并设定 T3 超时。
// 3. 构造 HSMS data frame。
// 4. 把 SECS 消息编码成 payload。
// 5. 发出去。
// 6. 同步等待 future 返回响应。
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

    // 这个 future 的完成来源有三种：
    // 1. 正常响应：MessageRouter::try_complete_response
    // 2. 特殊错误：on_data_message() 中的 stream 9 处理
    // 3. 超时：housekeeping_loop() 中调用 expire_timeouts()
    return future.get();
}

}  // namespace secsgem::app

#endif
