#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

#include "secsgem/app/host_service.hpp"

namespace secsgem::web {

struct WebDashboardOptions {
    std::string config_path{"configs/host.yaml"};
    std::string host{"127.0.0.1"};
    std::uint16_t port{8080};
};

class WebDashboardApp {
public:
    explicit WebDashboardApp(WebDashboardOptions options = {});
    ~WebDashboardApp();

    void start();
    void stop();

    std::string url() const;

private:
    void start_host_service();
    void stop_host_service();
    void start_http_server();
    void stop_http_server();
    void accept_loop();
    void handle_client(std::uintptr_t client_socket);
    std::string build_status_json() const;
    std::string build_logs_json(const std::string& channel, std::size_t limit) const;
    std::string build_action_json(const std::string& action, const std::string& body);

    WebDashboardOptions options_;
    secsgem::app::HostService host_service_{};
    mutable std::mutex service_mutex_;
    std::atomic<bool> started_{false};
    std::atomic<bool> server_running_{false};
    std::thread accept_thread_;
    std::uintptr_t listen_socket_{static_cast<std::uintptr_t>(-1)};
};

}  // namespace secsgem::web
