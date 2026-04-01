#pragma once

#include <string>

#include "secsgem/config/config_model.hpp"

namespace secsgem::config {

class ConfigLoader {
public:
    static ConfigModel load(const std::string& path);
    static void validate(const ConfigModel& config);
};

}  // namespace secsgem::config
