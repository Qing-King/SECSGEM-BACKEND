#include <exception>
#include <iostream>
#include <string>

#include "secsgem/app/command_dispatcher.hpp"
#include "secsgem/app/host_service.hpp"

int main(int argc, char* argv[]) {
    std::string config_path = "configs/host.yaml";
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--config" && i + 1 < argc) {
            config_path = argv[++i];
        }
    }

    try {
        secsgem::app::HostService host_service;
        host_service.init(config_path);
        host_service.start();

        secsgem::app::CommandDispatcher dispatcher(host_service);
        std::cout << "SECS/GEM Host CLI demo. Type 'help' for commands." << std::endl;

        std::string line;
        while (std::cout << "> " && std::getline(std::cin, line)) {
            try {
                if (!dispatcher.dispatch(line)) {
                    break;
                }
            } catch (const std::exception& ex) {
                std::cerr << "command failed: " << ex.what() << std::endl;
            }
        }

        host_service.stop();
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "fatal: " << ex.what() << std::endl;
        return 1;
    }
}
