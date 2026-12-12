#pragma once

#include "config_manager.h"
#include <ctime>

struct BusEtaResult {
    bool valid = false;
    int etaMinutes = -1;     // -1 means unavailable / no upcoming bus
    int nextEtaMinutes = -1; // -1 means unavailable / no 2nd upcoming bus
};

class BusApi {
public:
    BusEtaResult fetchEta(const BusRouteSlot& slot, time_t nowEpoch);
};
