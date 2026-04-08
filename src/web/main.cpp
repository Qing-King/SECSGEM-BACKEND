#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

#include "secsgem/web/web_dashboard_app.hpp"

namespace {

std::condition_variable g_shutdown_cv;
std::mutex g_shutdown_mutex;
std::atomic<bool> g_shutdown_requested{false};

void request_shutdown() {
    g_shutdown_requested = true;
    g_shutdown_cv.notify_all();
}

BOOL WINAPI console_handler(DWORD signal) {
    switch (signal) {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
    case CTRL_CLOSE_EVENT:
    case CTRL_LOGOFF_EVENT:
    case CTRL_SHUTDOWN_EVENT:
        request_shutdown();
        return TRUE;
    default:
        return FALSE;
    }
}

std::uint16_t parse_port(const std::string& value) {
    const auto parsed = std::stoul(value);
    if (parsed == 0 || parsed > 65535UL) {
        throw std::runtime_error("http port must be between 1 and 65535");
    }
    return static_cast<std::uint16_t>(parsed);
}

void maybe_open_browser(const std::string& url) {
    const auto result =
        reinterpret_cast<std::intptr_t>(ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
    if (result <= 32) {
        std::cerr << "warning: failed to open browser automatically, please open " << url << std::endl;
    }
}

std::string usage_text() {
    return "Usage:\n"
           "  secsgem_web_gui.exe [--config PATH] [--http-host HOST] [--http-port PORT] [--no-browser]\n";
}

}  // namespace

int main(int argc, char* argv[]) {
    secsgem::web::WebDashboardOptions options;
    bool open_browser = true;

    try {
        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--config" && i + 1 < argc) {
                options.config_path = argv[++i];
            } else if (arg == "--http-host" && i + 1 < argc) {
                options.host = argv[++i];
            } else if (arg == "--http-port" && i + 1 < argc) {
                options.port = parse_port(argv[++i]);
            } else if (arg == "--no-browser") {
                open_browser = false;
            } else if (arg == "--help" || arg == "-h") {
                std::cout << usage_text();
                return 0;
            } else {
                throw std::runtime_error("unknown argument: " + arg);
            }
        }

        if (!SetConsoleCtrlHandler(console_handler, TRUE)) {
            throw std::runtime_error("failed to install console handler");
        }

        secsgem::web::WebDashboardApp app(options);
        app.start();

        std::cout << "SECS/GEM Host browser dashboard is running at " << app.url() << std::endl;
        std::cout << "Press Ctrl+C to stop." << std::endl;

        if (open_browser) {
            maybe_open_browser(app.url());
        }

        std::unique_lock<std::mutex> lock(g_shutdown_mutex);
        g_shutdown_cv.wait(lock, []() {
            return g_shutdown_requested.load();
        });

        app.stop();
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "fatal: " << ex.what() << std::endl;
        return 1;
    }
}
