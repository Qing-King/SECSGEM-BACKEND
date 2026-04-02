#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "secsgem/app/command_dispatcher.hpp"
#include "secsgem/app/host_service.hpp"
#include "secsgem/config/config_loader.hpp"
#include "secsgem/hsms/hsms_codec.hpp"
#include "secsgem/infra/logger.hpp"
#include "secsgem/secs2/secs2_codec.hpp"
#include "secsgem/secs2/standard_messages.hpp"
#include "secsgem/session/transaction_manager.hpp"
#include "support/mock_equipment.hpp"

namespace {

void require_true(bool value, const std::string& message) {
    if (!value) {
        throw std::runtime_error(message);
    }
}

template <typename T, typename U>
void require_equal(const T& lhs, const U& rhs, const std::string& message) {
    if (!(lhs == rhs)) {
        throw std::runtime_error(message);
    }
}

bool wait_until(const std::function<bool()>& predicate, std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        if (predicate()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return predicate();
}

void require_contains(const std::string& haystack,
                      const std::string& needle,
                      const std::string& message) {
    if (haystack.find(needle) == std::string::npos) {
        throw std::runtime_error(message + ": missing '" + needle + "'");
    }
}

void require_matches(const std::string& value,
                     const std::regex& pattern,
                     const std::string& message) {
    if (!std::regex_match(value, pattern)) {
        throw std::runtime_error(message + ": got '" + value + "'");
    }
}

std::string read_text_file(const std::string& path) {
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("failed to open file: " + path);
    }
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        lines.push_back(line);
    }
    return lines;
}

void clear_log_family(const std::string& log_file) {
    std::filesystem::remove(log_file);
    std::filesystem::remove(secsgem::infra::Logger::derive_protocol_log_path(log_file, "hsms"));
    std::filesystem::remove(secsgem::infra::Logger::derive_protocol_log_path(log_file, "tcp"));
}

class NullStreamBuffer : public std::streambuf {
protected:
    int overflow(int character) override {
        return character;
    }
};

class ScopedStreamRedirect {
public:
    ScopedStreamRedirect(std::ostream& stream, std::streambuf& replacement)
        : stream_(stream),
          original_(stream.rdbuf(&replacement)) {}

    ~ScopedStreamRedirect() {
        stream_.rdbuf(original_);
    }

private:
    std::ostream& stream_;
    std::streambuf* original_;
};

secsgem::config::ConfigModel make_test_config(std::uint16_t port, const std::string& log_file) {
    secsgem::config::ConfigModel config;
    config.equipment.ip = "127.0.0.1";
    config.equipment.port = port;
    config.reconnect.enabled = true;
    config.reconnect.initial_delay_ms = 200;
    config.reconnect.max_delay_ms = 1000;
    config.reconnect.backoff_factor = 2.0;
    config.logging.console = false;
    config.logging.protocol_console = false;
    config.logging.file = log_file;
    config.secsgem.device_id = 2345;
    return config;
}

class HostIntegrationFixture {
public:
    HostIntegrationFixture(std::uint16_t port, const std::string& log_file)
        : equipment_(port) {
        clear_log_family(log_file);
        equipment_.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(150));

        host_.init(make_test_config(port, log_file));
        host_.start();

        require_true(host_.connect(), "host connect should succeed");
        require_true(wait_until([this]() {
            return host_.state() == secsgem::hsms::HsmsState::selected;
        }, std::chrono::milliseconds(1500)), "host should reach selected state");
    }

    ~HostIntegrationFixture() {
        host_.disconnect();
        host_.stop();
        equipment_.stop();
    }

    secsgem::app::HostService& host() {
        return host_;
    }

    secsgem::tests::MockEquipment& equipment() {
        return equipment_;
    }

private:
    secsgem::tests::MockEquipment equipment_;
    secsgem::app::HostService host_;
};

struct S2f15BenchmarkOptions {
    std::size_t iterations{200};
    std::size_t warmup{20};
    std::uint32_t ecid{1};
    std::string value{"123"};
    std::uint16_t port{5002};
};

struct S2f15BenchmarkStats {
    double total_ms{0.0};
    double average_ms{0.0};
    double min_ms{0.0};
    double p50_ms{0.0};
    double p95_ms{0.0};
    double max_ms{0.0};
    double throughput_per_second{0.0};
};

struct ProgramOptions {
    bool show_help{false};
    bool run_s2f15_benchmark{false};
    S2f15BenchmarkOptions s2f15_benchmark{};
};

std::size_t parse_size_t_argument(const std::string& option_name, const std::string& value) {
    std::size_t parsed_length = 0;
    const auto parsed = std::stoull(value, &parsed_length);
    if (parsed_length != value.size()) {
        throw std::runtime_error("invalid value for " + option_name + ": " + value);
    }
    return static_cast<std::size_t>(parsed);
}

std::uint32_t parse_u32_argument(const std::string& option_name, const std::string& value) {
    std::size_t parsed_length = 0;
    const auto parsed = std::stoull(value, &parsed_length);
    if (parsed_length != value.size() ||
        parsed > static_cast<unsigned long long>(std::numeric_limits<std::uint32_t>::max())) {
        throw std::runtime_error("invalid value for " + option_name + ": " + value);
    }
    return static_cast<std::uint32_t>(parsed);
}

std::uint16_t parse_u16_argument(const std::string& option_name, const std::string& value) {
    std::size_t parsed_length = 0;
    const auto parsed = std::stoull(value, &parsed_length);
    if (parsed_length != value.size() ||
        parsed > static_cast<unsigned long long>(std::numeric_limits<std::uint16_t>::max())) {
        throw std::runtime_error("invalid value for " + option_name + ": " + value);
    }
    return static_cast<std::uint16_t>(parsed);
}

std::string require_option_value(int argc, char* argv[], int& index, const std::string& option_name) {
    if (index + 1 >= argc) {
        throw std::runtime_error(option_name + " expects a value");
    }
    return argv[++index];
}

std::string usage_text() {
    return "Usage:\n"
           "  secsgem_tests.exe\n"
           "  secsgem_tests.exe --benchmark-s2f15 [--iterations N] [--warmup N] [--ecid ID] [--value VALUE] [--port PORT]\n";
}

ProgramOptions parse_program_options(int argc, char* argv[]) {
    ProgramOptions options;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            options.show_help = true;
        } else if (arg == "--benchmark-s2f15") {
            options.run_s2f15_benchmark = true;
        } else if (arg == "--iterations") {
            options.s2f15_benchmark.iterations =
                parse_size_t_argument(arg, require_option_value(argc, argv, i, arg));
        } else if (arg == "--warmup") {
            options.s2f15_benchmark.warmup =
                parse_size_t_argument(arg, require_option_value(argc, argv, i, arg));
        } else if (arg == "--ecid") {
            options.s2f15_benchmark.ecid =
                parse_u32_argument(arg, require_option_value(argc, argv, i, arg));
        } else if (arg == "--value") {
            options.s2f15_benchmark.value = require_option_value(argc, argv, i, arg);
        } else if (arg == "--port") {
            options.s2f15_benchmark.port =
                parse_u16_argument(arg, require_option_value(argc, argv, i, arg));
        } else {
            throw std::runtime_error("unknown argument: " + arg);
        }
    }

    if (options.run_s2f15_benchmark && options.s2f15_benchmark.iterations == 0) {
        throw std::runtime_error("--iterations must be greater than 0");
    }

    return options;
}

double percentile_value(std::vector<double> samples, double percentile) {
    if (samples.empty()) {
        return 0.0;
    }

    std::sort(samples.begin(), samples.end());
    const auto index = static_cast<std::size_t>(
        percentile * static_cast<double>(samples.size() - 1));
    return samples[index];
}

S2f15BenchmarkStats run_s2f15_benchmark(const S2f15BenchmarkOptions& options) {
    HostIntegrationFixture fixture(options.port, "logs/s2f15_benchmark.log");
    auto& host = fixture.host();

    const auto verification = host.send_s2f15(options.ecid, options.value);
    require_equal(secsgem::secs2::StandardMessages::parse_ack_byte(verification),
                  0,
                  "s2f16 ack mismatch before benchmark");

    secsgem::app::CommandDispatcher dispatcher(host);
    const std::string command = "s2f15 " + std::to_string(options.ecid) + " " + options.value;
    std::vector<double> latencies_ms;
    latencies_ms.reserve(options.iterations);

    // Suppress per-command output so the benchmark focuses on the command path itself.
    NullStreamBuffer null_stream_buffer;
    ScopedStreamRedirect suppress_stdout(std::cout, null_stream_buffer);

    for (std::size_t i = 0; i < options.warmup; ++i) {
        require_true(dispatcher.dispatch(command), "benchmark warmup command should continue");
    }

    const auto total_start = std::chrono::steady_clock::now();
    for (std::size_t i = 0; i < options.iterations; ++i) {
        const auto start = std::chrono::steady_clock::now();
        require_true(dispatcher.dispatch(command), "benchmark command should continue");
        const auto end = std::chrono::steady_clock::now();
        latencies_ms.push_back(std::chrono::duration<double, std::milli>(end - start).count());
    }
    const auto total_end = std::chrono::steady_clock::now();

    const auto [min_it, max_it] = std::minmax_element(latencies_ms.begin(), latencies_ms.end());
    const double total_ms = std::chrono::duration<double, std::milli>(total_end - total_start).count();
    const double average_ms = std::accumulate(latencies_ms.begin(), latencies_ms.end(), 0.0) /
                              static_cast<double>(latencies_ms.size());

    S2f15BenchmarkStats stats;
    stats.total_ms = total_ms;
    stats.average_ms = average_ms;
    stats.min_ms = *min_it;
    stats.p50_ms = percentile_value(latencies_ms, 0.50);
    stats.p95_ms = percentile_value(latencies_ms, 0.95);
    stats.max_ms = *max_it;
    stats.throughput_per_second = static_cast<double>(options.iterations) * 1000.0 / total_ms;
    return stats;
}

void print_s2f15_benchmark_report(const S2f15BenchmarkOptions& options,
                                  const S2f15BenchmarkStats& stats) {
    std::cout << std::fixed << std::setprecision(3);
    std::cout << "[BENCH] s2f15 command" << std::endl;
    std::cout << "command: s2f15 " << options.ecid << " " << options.value << std::endl;
    std::cout << "warmup: " << options.warmup << std::endl;
    std::cout << "iterations: " << options.iterations << std::endl;
    std::cout << "total_ms: " << stats.total_ms << std::endl;
    std::cout << "avg_ms: " << stats.average_ms << std::endl;
    std::cout << "min_ms: " << stats.min_ms << std::endl;
    std::cout << "p50_ms: " << stats.p50_ms << std::endl;
    std::cout << "p95_ms: " << stats.p95_ms << std::endl;
    std::cout << "max_ms: " << stats.max_ms << std::endl;
    std::cout << "throughput_rps: " << stats.throughput_per_second << std::endl;
}

void test_config_loader() {
    const auto config = secsgem::config::ConfigLoader::load("configs/host.yaml");
    require_equal(config.equipment.ip, std::string("127.0.0.1"), "config ip mismatch");
    require_equal(config.equipment.port, static_cast<std::uint16_t>(5000), "config port mismatch");
    require_true(config.logging.protocol_console, "protocol console flag should be enabled");
    require_equal(config.secsgem.device_id, static_cast<std::uint16_t>(2345), "device_id mismatch");
}

void test_hsms_codec_roundtrip() {
    secsgem::hsms::HsmsMessage message;
    message.header.session_id = 0x1234;
    message.header.stream = 1;
    message.header.function = 13;
    message.header.w_bit = true;
    message.header.p_type = 0;
    message.header.s_type = 0;
    message.header.system_bytes = 0x01020304;
    message.payload = {0x41, 0x42, 0x43};

    const auto encoded = secsgem::hsms::HsmsCodec::encode(message);
    const auto decoded = secsgem::hsms::HsmsCodec::decode(encoded);

    require_equal(decoded.header.session_id, message.header.session_id, "hsms session id mismatch");
    require_equal(decoded.header.stream, message.header.stream, "hsms stream mismatch");
    require_equal(decoded.header.function, message.header.function, "hsms function mismatch");
    require_equal(decoded.header.system_bytes, message.header.system_bytes, "hsms system bytes mismatch");
    require_equal(decoded.payload, message.payload, "hsms payload mismatch");
}

void test_secs2_codec_roundtrip() {
    secsgem::secs2::Secs2Message message;
    message.stream = 2;
    message.function = 41;
    message.wbit = true;
    message.system_bytes = 7;
    message.root_item = secsgem::secs2::Secs2Item::make_list({
        secsgem::secs2::Secs2Item::make_ascii("START"),
        secsgem::secs2::Secs2Item::make_list({
            secsgem::secs2::Secs2Item::make_list({
                secsgem::secs2::Secs2Item::make_ascii("LOT"),
                secsgem::secs2::Secs2Item::make_ascii("A001"),
            }),
            secsgem::secs2::Secs2Item::make_list({
                secsgem::secs2::Secs2Item::make_ascii("COUNT"),
                secsgem::secs2::Secs2Item::make_u4({25}),
            }),
        }),
    });

    const auto encoded = secsgem::secs2::Secs2Codec::encode(message);
    secsgem::hsms::HsmsHeader header;
    header.stream = message.stream;
    header.function = message.function;
    header.w_bit = message.wbit;
    header.system_bytes = message.system_bytes;

    const auto decoded = secsgem::secs2::Secs2Codec::decode(encoded, header);
    require_true(decoded.root_item.has_value(), "secs2 root missing");
    require_true(decoded.root_item.value() == message.root_item.value(), "secs2 roundtrip mismatch");
}

void test_secs2_codec_binary_ack_layout() {
    secsgem::secs2::Secs2Message message;
    message.stream = 1;
    message.function = 18;
    message.system_bytes = 2;
    message.root_item = secsgem::secs2::Secs2Item::make_binary({0x00});

    const auto encoded = secsgem::secs2::Secs2Codec::encode(message);
    require_equal(encoded, std::vector<std::uint8_t>({0x21, 0x01, 0x00}), "binary ack encoding mismatch");

    secsgem::hsms::HsmsHeader header;
    header.stream = message.stream;
    header.function = message.function;
    header.system_bytes = message.system_bytes;

    const auto decoded = secsgem::secs2::Secs2Codec::decode(encoded, header);
    require_true(decoded.root_item.has_value(), "binary ack root missing");
    require_true(decoded.root_item.value() == message.root_item.value(), "binary ack decode mismatch");
}

void test_transaction_timeout() {
    secsgem::session::TransactionManager manager;
    auto future = manager.register_request(1, std::chrono::milliseconds(10), "timeout-case");
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const auto expired = manager.expire_timeouts();
    require_equal(expired.size(), static_cast<std::size_t>(1), "expected one timeout");
    bool threw = false;
    try {
        future.get();
    } catch (const std::exception&) {
        threw = true;
    }
    require_true(threw, "future should throw on timeout");
}

void test_integration_host_and_mock_equipment() {
    NullStreamBuffer null_stream_buffer;
    ScopedStreamRedirect suppress_stdout(std::cout, null_stream_buffer);

    const std::string base_log_file = "logs/test.log";
    HostIntegrationFixture fixture(5001, base_log_file);
    auto& host = fixture.host();
    auto& equipment = fixture.equipment();

    require_true(host.linktest(), "linktest should succeed");

    const auto s1f2 = host.send_s1f1();
    require_equal(s1f2.stream, static_cast<std::uint8_t>(1), "unexpected s1f2 stream");
    require_equal(s1f2.function, static_cast<std::uint8_t>(2), "unexpected s1f2 function");

    const auto s1f16 = host.send_s1f15();
    require_equal(secsgem::secs2::StandardMessages::parse_ack_byte(s1f16), 0, "s1f16 ack mismatch");

    const auto s1f18 = host.send_s1f17();
    require_equal(secsgem::secs2::StandardMessages::parse_ack_byte(s1f18), 0, "s1f18 ack mismatch");

    const auto s1f14 = host.send_s1f13("HOST", "0.1.0");
    require_equal(secsgem::secs2::StandardMessages::parse_ack_byte(s1f14), 0, "s1f14 ack mismatch");

    const auto s2f14 = host.send_s2f13({1, 2});
    require_equal(s2f14.stream, static_cast<std::uint8_t>(2), "unexpected s2f14 stream");
    require_equal(s2f14.function, static_cast<std::uint8_t>(14), "unexpected s2f14 function");

    const auto s2f16 = host.send_s2f15(1, "123");
    require_equal(secsgem::secs2::StandardMessages::parse_ack_byte(s2f16), 0, "s2f16 ack mismatch");

    const auto s2f42 = host.send_s2f41("START", {{"LOT", "A001"}, {"COUNT", "25"}});
    require_equal(secsgem::secs2::StandardMessages::parse_ack_byte(s2f42), 0, "s2f42 ack mismatch");

    require_true(host.deselect(), "deselect should succeed");
    require_true(host.select(), "re-select should succeed");

    equipment.disconnect_client();
    require_true(wait_until([&host]() {
        return host.state() != secsgem::hsms::HsmsState::selected;
    }, std::chrono::milliseconds(1500)), "host should observe disconnect");
    require_true(wait_until([&host]() {
        return host.state() == secsgem::hsms::HsmsState::selected;
    }, std::chrono::milliseconds(3000)), "host should auto reconnect to selected");

    require_true(!equipment.transcript().empty(), "mock equipment transcript should not be empty");

    const auto hsms_log_file = secsgem::infra::Logger::derive_protocol_log_path(base_log_file, "hsms");
    const auto tcp_log_file = secsgem::infra::Logger::derive_protocol_log_path(base_log_file, "tcp");
    const auto hsms_log = read_text_file(hsms_log_file);
    const auto tcp_log = read_text_file(tcp_log_file);

    require_contains(hsms_log, "[HSMS] TX Data S1F1", "hsms log should contain transmitted s1f1");
    require_contains(hsms_log, "[HSMS] RX Data S1F2", "hsms log should contain received s1f2");
    require_contains(hsms_log, "[HSMS] TX Data S1F15", "hsms log should contain transmitted s1f15");
    require_contains(hsms_log, "[HSMS] RX Data S1F16", "hsms log should contain received s1f16");
    require_contains(hsms_log, "[HSMS] TX Data S1F17", "hsms log should contain transmitted s1f17");
    require_contains(hsms_log, "[HSMS] RX Data S1F18", "hsms log should contain received s1f18");
    require_contains(hsms_log, "[HSMS] TX Data S2F15", "hsms log should contain transmitted s2f15");
    require_contains(hsms_log, "[HSMS] RX Data S2F16", "hsms log should contain received s2f16");
    require_contains(tcp_log, "[TCP] TX len=", "tcp log should contain transmitted frames");
    require_contains(tcp_log, "[TCP] RX len=", "tcp log should contain received frames");
    require_contains(tcp_log, "09 29 81 01", "tcp log should contain s1f1 device id header bytes");
    require_contains(tcp_log, "81 01", "tcp log should contain s1f1 header bytes");
    require_contains(tcp_log, "82 0F", "tcp log should contain s2f15 header bytes");
}

void test_host_replies_to_equipment_s1f1() {
    const std::string base_log_file = "logs/host_replies_to_equipment_s1f1.log";
    HostIntegrationFixture fixture(5005, base_log_file);
    auto& equipment = fixture.equipment();

    const auto response = equipment.request_s1f1_from_host();
    require_equal(response.stream, static_cast<std::uint8_t>(1), "unexpected s1f2 stream");
    require_equal(response.function, static_cast<std::uint8_t>(2), "unexpected s1f2 function");
    require_equal(response.system_bytes, static_cast<std::uint32_t>(0x701), "unexpected s1f2 system bytes");
    require_true(!response.wbit, "s1f2 should not set wbit");
    require_true(response.root_item.has_value(), "s1f2 should include online data");
    require_equal(response.root_item->format(),
                  secsgem::secs2::ItemFormat::list,
                  "s1f2 body should be a list");

    const auto& items = response.root_item->list_items();
    require_equal(items.size(), static_cast<std::size_t>(2), "s1f2 body should contain mdln and softrev");
    require_equal(items[0].ascii_value(), std::string("HOST"), "unexpected s1f2 mdln");
    require_equal(items[1].ascii_value(), std::string("0.1.0"), "unexpected s1f2 softrev");

    const auto hsms_log_file = secsgem::infra::Logger::derive_protocol_log_path(base_log_file, "hsms");
    const auto hsms_log = read_text_file(hsms_log_file);
    require_contains(hsms_log, "[HSMS] RX Data S1F1", "hsms log should contain received equipment s1f1");
    require_contains(hsms_log, "[HSMS] TX Data S1F2", "hsms log should contain transmitted s1f2 reply");
}

void test_host_replies_to_equipment_s1f13() {
    const std::string base_log_file = "logs/host_replies_to_equipment_s1f13.log";
    HostIntegrationFixture fixture(5006, base_log_file);
    auto& equipment = fixture.equipment();

    const auto response = equipment.request_response_from_host(
        secsgem::secs2::StandardMessages::build_s1f13(0x702, "EQP", "9.9.9"));
    require_equal(response.stream, static_cast<std::uint8_t>(1), "unexpected s1f14 stream");
    require_equal(response.function, static_cast<std::uint8_t>(14), "unexpected s1f14 function");
    require_equal(response.system_bytes, static_cast<std::uint32_t>(0x702), "unexpected s1f14 system bytes");
    require_true(!response.wbit, "s1f14 should not set wbit");
    require_true(response.root_item.has_value(), "s1f14 should include ack body");
    require_equal(response.root_item->format(),
                  secsgem::secs2::ItemFormat::list,
                  "s1f14 body should be a list");

    const auto& items = response.root_item->list_items();
    require_equal(items.size(), static_cast<std::size_t>(2), "s1f14 body should contain commack and list");
    require_equal(items[0].format(), secsgem::secs2::ItemFormat::binary, "s1f14 commack should be binary");
    require_equal(items[0].byte_values(), std::vector<std::uint8_t>({0x00}), "unexpected s1f14 commack");
    require_equal(items[1].format(), secsgem::secs2::ItemFormat::list, "s1f14 second item should be a list");
    require_equal(items[1].list_items().size(), static_cast<std::size_t>(0), "s1f14 list should be empty");

    const auto hsms_log_file = secsgem::infra::Logger::derive_protocol_log_path(base_log_file, "hsms");
    const auto hsms_log = read_text_file(hsms_log_file);
    require_contains(hsms_log, "[HSMS] RX Data S1F13", "hsms log should contain received equipment s1f13");
    require_contains(hsms_log, "[HSMS] TX Data S1F14", "hsms log should contain transmitted s1f14 reply");
}

void test_host_replies_to_equipment_s5f1() {
    const std::string base_log_file = "logs/host_replies_to_equipment_s5f1.log";
    HostIntegrationFixture fixture(5007, base_log_file);
    auto& equipment = fixture.equipment();

    secsgem::secs2::Secs2Message alarm_report;
    alarm_report.stream = 5;
    alarm_report.function = 1;
    alarm_report.wbit = true;
    alarm_report.system_bytes = 0x703;
    alarm_report.root_item = secsgem::secs2::Secs2Item::make_list({
        secsgem::secs2::Secs2Item::make_binary({0x00}),
        secsgem::secs2::Secs2Item::make_u4({134447330}),
        secsgem::secs2::Secs2Item::make_ascii("3-28 System responded too slow"),
    });

    const auto response = equipment.request_response_from_host(alarm_report);
    require_equal(response.stream, static_cast<std::uint8_t>(5), "unexpected s5f2 stream");
    require_equal(response.function, static_cast<std::uint8_t>(2), "unexpected s5f2 function");
    require_equal(response.system_bytes, static_cast<std::uint32_t>(0x703), "unexpected s5f2 system bytes");
    require_true(!response.wbit, "s5f2 should not set wbit");
    require_true(response.root_item.has_value(), "s5f2 should include ack body");
    require_equal(response.root_item->format(),
                  secsgem::secs2::ItemFormat::binary,
                  "s5f2 body should be binary");
    require_equal(response.root_item->byte_values(), std::vector<std::uint8_t>({0x00}), "unexpected s5f2 ack");

    const auto hsms_log_file = secsgem::infra::Logger::derive_protocol_log_path(base_log_file, "hsms");
    const auto hsms_log = read_text_file(hsms_log_file);
    require_contains(hsms_log, "[HSMS] RX Data S5F1", "hsms log should contain received equipment s5f1");
    require_contains(hsms_log, "[HSMS] TX Data S5F2", "hsms log should contain transmitted s5f2 reply");

    const auto app_log = read_text_file(base_log_file);
    require_contains(app_log, "received unsolicited message: S5F1", "app log should retain s5f1 unsolicited record");
}

void test_command_dispatcher_connect_failure_has_timestamp() {
    auto config = make_test_config(0, "logs/command_dispatcher_connect_failure.log");
    config.equipment.ip = "256.256.256.256";

    secsgem::app::HostService host;
    host.init(config);

    secsgem::app::CommandDispatcher dispatcher(host);
    std::ostringstream output;
    ScopedStreamRedirect capture_stdout(std::cout, *output.rdbuf());

    require_true(dispatcher.dispatch("connect"), "connect command should continue after failure");

    require_matches(
        output.str(),
        std::regex(R"(^\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2} connect failed\r?\n$)"),
        "connect failure output should include timestamp");
}

void test_command_dispatcher_control_commands_have_timestamps() {
    auto config = make_test_config(0, "logs/command_dispatcher_control_commands.log");
    config.equipment.ip = "256.256.256.256";

    secsgem::app::HostService host;
    host.init(config);

    secsgem::app::CommandDispatcher dispatcher(host);
    std::ostringstream output;
    ScopedStreamRedirect capture_stdout(std::cout, *output.rdbuf());

    require_true(dispatcher.dispatch("disconnect"), "disconnect command should continue");
    require_true(dispatcher.dispatch("select"), "select command should continue");
    require_true(dispatcher.dispatch("deselect"), "deselect command should continue");
    require_true(dispatcher.dispatch("linktest"), "linktest command should continue");

    const auto lines = split_lines(output.str());
    require_equal(lines.size(), static_cast<std::size_t>(4), "unexpected number of control command output lines");
    require_matches(lines[0],
                    std::regex(R"(^\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2} disconnected$)"),
                    "disconnect output should include timestamp");
    require_matches(lines[1],
                    std::regex(R"(^\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2} select failed$)"),
                    "select output should include timestamp");
    require_matches(lines[2],
                    std::regex(R"(^\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2} deselect failed$)"),
                    "deselect output should include timestamp");
    require_matches(lines[3],
                    std::regex(R"(^\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2} linktest failed$)"),
                    "linktest output should include timestamp");
}

void test_command_dispatcher_online_alias() {
    HostIntegrationFixture fixture(5003, "logs/command_dispatcher_online.log");
    secsgem::app::CommandDispatcher dispatcher(fixture.host());
    std::ostringstream output;
    ScopedStreamRedirect capture_stdout(std::cout, *output.rdbuf());

    require_true(dispatcher.dispatch("online"), "online command should continue");
    require_contains(output.str(), "S1F18", "online command should print s1f18 response");
}

void test_command_dispatcher_offline_alias() {
    HostIntegrationFixture fixture(5004, "logs/command_dispatcher_offline.log");
    secsgem::app::CommandDispatcher dispatcher(fixture.host());
    std::ostringstream output;
    ScopedStreamRedirect capture_stdout(std::cout, *output.rdbuf());

    require_true(dispatcher.dispatch("offline"), "offline command should continue");
    require_contains(output.str(), "S1F16", "offline command should print s1f16 response");
}

void test_stream9_error_completes_pending_request() {
    HostIntegrationFixture fixture(5008, "logs/stream9_error_completion.log");
    auto& host = fixture.host();

    const auto start = std::chrono::steady_clock::now();
    const auto response = host.send_s1f13();
    const auto elapsed = std::chrono::steady_clock::now() - start;

    require_equal(response.stream, static_cast<std::uint8_t>(9), "unexpected stream for stream 9 completion");
    require_equal(response.function, static_cast<std::uint8_t>(7), "unexpected function for stream 9 completion");
    require_true(elapsed < std::chrono::seconds(1), "stream 9 completion should not wait for t3 timeout");
}

void test_command_dispatcher_s1f13_uses_default_identity() {
    HostIntegrationFixture fixture(5009, "logs/command_dispatcher_s1f13.log");
    secsgem::app::CommandDispatcher dispatcher(fixture.host());
    std::ostringstream output;
    ScopedStreamRedirect capture_stdout(std::cout, *output.rdbuf());

    require_true(dispatcher.dispatch("s1f13"), "s1f13 command should continue");
    require_contains(output.str(), "S1F14", "s1f13 command should use default identity instead of triggering stream 9");
}

}  // namespace

int main(int argc, char* argv[]) {
    try {
        const auto options = parse_program_options(argc, argv);
        if (options.show_help) {
            std::cout << usage_text();
            return 0;
        }

        if (options.run_s2f15_benchmark) {
            const auto stats = run_s2f15_benchmark(options.s2f15_benchmark);
            print_s2f15_benchmark_report(options.s2f15_benchmark, stats);
            return 0;
        }
    } catch (const std::exception& ex) {
        std::cerr << "[FAIL] argument_parsing_or_benchmark: " << ex.what() << std::endl;
        return 1;
    }

    struct TestCase {
        const char* name;
        std::function<void()> fn;
    };

    const std::vector<TestCase> tests = {
        {"config_loader", test_config_loader},
        {"hsms_codec_roundtrip", test_hsms_codec_roundtrip},
        {"secs2_codec_roundtrip", test_secs2_codec_roundtrip},
        {"secs2_codec_binary_ack_layout", test_secs2_codec_binary_ack_layout},
        {"transaction_timeout", test_transaction_timeout},
        {"integration_host_mock_equipment", test_integration_host_and_mock_equipment},
        {"host_replies_to_equipment_s1f1", test_host_replies_to_equipment_s1f1},
        {"host_replies_to_equipment_s1f13", test_host_replies_to_equipment_s1f13},
        {"host_replies_to_equipment_s5f1", test_host_replies_to_equipment_s5f1},
        {"command_dispatcher_connect_failure_has_timestamp", test_command_dispatcher_connect_failure_has_timestamp},
        {"command_dispatcher_control_commands_have_timestamps", test_command_dispatcher_control_commands_have_timestamps},
        {"command_dispatcher_offline_alias", test_command_dispatcher_offline_alias},
        {"command_dispatcher_online_alias", test_command_dispatcher_online_alias},
        {"stream9_error_completes_pending_request", test_stream9_error_completes_pending_request},
        {"command_dispatcher_s1f13_uses_default_identity", test_command_dispatcher_s1f13_uses_default_identity},
    };

    int passed = 0;
    for (const auto& test : tests) {
        try {
            test.fn();
            ++passed;
            std::cout << "[PASS] " << test.name << std::endl;
        } catch (const std::exception& ex) {
            std::cerr << "[FAIL] " << test.name << ": " << ex.what() << std::endl;
            return 1;
        }
    }

    std::cout << passed << " tests passed" << std::endl;
    return 0;
}
