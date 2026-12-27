#pragma once

#include "core/device.hpp"

#include <string>
#include <vector>

namespace geartune {

std::string snapshots_to_diagnostic_json(const std::vector<DeviceSnapshot>& snapshots);

} // namespace geartune
