#include <cstdint>
#include <functional>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace demo {

class MiniConnection {
public:
    using ConnectedHandler = std::function<void()>;
    using DisconnectedHandler = std::function<void()>;
    using PacketHandler = std::function<void(const std::vector<std::uint8_t>&)>;

    void set_on_connected(ConnectedHandler handler) {
        std::cout << "[MiniConnection] set_on_connected(): storing callback" << std::endl;
        on_connected_ = std::move(handler);
    }

    void set_on_disconnected(DisconnectedHandler handler) {
        std::cout << "[MiniConnection] set_on_disconnected(): storing callback" << std::endl;
        on_disconnected_ = std::move(handler);
    }

    void set_on_packet_received(PacketHandler handler) {
        std::cout << "[MiniConnection] set_on_packet_received(): storing callback" << std::endl;
        on_packet_received_ = std::move(handler);
    }

    bool connect(bool simulate_success) {
        std::cout << "[MiniConnection] connect(): start" << std::endl;

        if (!simulate_success) {
            std::cout << "[MiniConnection] connect(): simulated TCP connect failed" << std::endl;
            return false;
        }

        connected_ = true;
        std::cout << "[MiniConnection] connect(): simulated TCP connect succeeded" << std::endl;

        ConnectedHandler handler = on_connected_;
        if (handler) {
            std::cout << "[MiniConnection] connect(): invoking stored on_connected callback now" << std::endl;
            handler();
        } else {
            std::cout << "[MiniConnection] connect(): no on_connected callback registered" << std::endl;
        }

        return true;
    }

    void close() {
        if (!connected_) {
            std::cout << "[MiniConnection] close(): already disconnected" << std::endl;
            return;
        }

        connected_ = false;
        std::cout << "[MiniConnection] close(): simulated socket closed" << std::endl;

        DisconnectedHandler handler = on_disconnected_;
        if (handler) {
            std::cout << "[MiniConnection] close(): invoking stored on_disconnected callback now" << std::endl;
            handler();
        }
    }

    void simulate_packet(const std::vector<std::uint8_t>& bytes) {
        std::cout << "[MiniConnection] simulate_packet(): packet arrived, size=" << bytes.size() << std::endl;

        PacketHandler handler = on_packet_received_;
        if (handler) {
            std::cout << "[MiniConnection] simulate_packet(): invoking stored packet callback now" << std::endl;
            handler(bytes);
        } else {
            std::cout << "[MiniConnection] simulate_packet(): no packet callback registered" << std::endl;
        }
    }

private:
    ConnectedHandler on_connected_{};
    DisconnectedHandler on_disconnected_{};
    PacketHandler on_packet_received_{};
    bool connected_{false};
};

class MiniHostService {
public:
    void init() {
        std::cout << "[MiniHostService] init(): wiring callbacks" << std::endl;
        wire_callbacks();
    }

    bool connect(bool simulate_success) {
        std::cout << "[MiniHostService] connect(): calling connection_.connect(...)" << std::endl;
        const bool ok = connection_.connect(simulate_success);
        std::cout << "[MiniHostService] connect(): return value = " << (ok ? "true" : "false") << std::endl;
        return ok;
    }

    void close() {
        connection_.close();
    }

    void simulate_packet(const std::vector<std::uint8_t>& bytes) {
        connection_.simulate_packet(bytes);
    }

private:
    void wire_callbacks() {
        connection_.set_on_connected([this]() {
            std::cout << "[MiniHostService] on_connected callback: entered" << std::endl;
            std::cout << "[MiniHostService] on_connected callback: this logic was only registered earlier" << std::endl;
            std::cout << "[MiniHostService] on_connected callback: it runs now because MiniConnection::connect() called handler()" << std::endl;

            state_ = "CONNECTED_NOT_SELECTED";
            std::cout << "[MiniHostService] on_connected callback: state -> " << state_ << std::endl;

            select();
        });

        connection_.set_on_disconnected([this]() {
            std::cout << "[MiniHostService] on_disconnected callback: entered" << std::endl;
            state_ = "DISCONNECTED";
            std::cout << "[MiniHostService] on_disconnected callback: state -> " << state_ << std::endl;
        });

        connection_.set_on_packet_received([](const std::vector<std::uint8_t>& bytes) {
            std::cout << "[MiniHostService] on_packet_received callback: got bytes =";
            for (std::uint8_t b : bytes) {
                std::cout << ' ' << static_cast<int>(b);
            }
            std::cout << std::endl;
        });
    }

    void select() {
        std::cout << "[MiniHostService] select(): called from inside on_connected callback" << std::endl;
        state_ = "SELECTED";
        std::cout << "[MiniHostService] select(): state -> " << state_ << std::endl;
    }

    MiniConnection connection_{};
    std::string state_{"DISCONNECTED"};
};

void print_usage() {
    std::cout << "Usage:\n"
              << "  callback_demo_minimal.exe\n"
              << "  callback_demo_minimal.exe --fail\n";
}

}  // namespace demo

int main(int argc, char* argv[]) {
    bool simulate_success = true;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--fail") {
            simulate_success = false;
        } else if (arg == "--help" || arg == "-h") {
            demo::print_usage();
            return 0;
        } else {
            std::cerr << "unknown argument: " << arg << std::endl;
            demo::print_usage();
            return 1;
        }
    }

    std::cout << "==== callback demo start ====" << std::endl;

    demo::MiniHostService host;
    host.init();

    std::cout << "\n---- step 1: call host.connect() ----" << std::endl;
    const bool ok = host.connect(simulate_success);

    if (!ok) {
        std::cout << "\n[main] connect failed, so the on_connected callback body never ran." << std::endl;
        std::cout << "==== callback demo end ====" << std::endl;
        return 0;
    }

    std::cout << "\n---- step 2: simulate one packet ----" << std::endl;
    host.simulate_packet({1, 2, 3, 4});

    std::cout << "\n---- step 3: close connection ----" << std::endl;
    host.close();

    std::cout << "==== callback demo end ====" << std::endl;
    return 0;
}
