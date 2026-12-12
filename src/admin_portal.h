#pragma once

#include <cstdint>
#include "config_manager.h"

class AdminPortal {
public:
    void run(ConfigManager& configMgr, AppConfig& cfg, uint32_t timeoutMs = 0);
};
