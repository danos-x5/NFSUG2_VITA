// Darius (Nikki fork, MIT) UG2 PerformanceConfigManager: the opponent setup tables (0x80034A30), one per car type in
// CarTypeInfos order, then PhysicsExtrema and the class acceleration curves.
#pragma once
#include "manager.h"
#include <functional>
#include <memory>

namespace ug2 { namespace bin {

const uint32_t PerformanceConfigsId = 0x80034A30;

struct CarEntry
{
    std::string name;
    bool racer;
};

// The car types in order, read at save time.
using CarLister = std::function<std::vector<CarEntry>()>;
// The racer whose table a car without one copies; empty: the first racer with setups.
using SetupDonor = std::function<std::string(const std::string& car)>;

std::unique_ptr<Manager> makePerformanceConfigs(CarLister cars, SetupDonor donor);

} }
