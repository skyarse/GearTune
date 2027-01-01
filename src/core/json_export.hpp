#pragma once

#include "core/device.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace geartune {

std::string snapshots_to_diagnostic_json(const std::vector<DeviceSnapshot>& snapshots);

enum class ReportMode { Create, Replace, FillEmpty };
enum class ReportResult { Saved, Occupied, Failed };
ReportResult save_report(const std::string& path, std::string_view json, ReportMode mode);

} // namespace geartune
