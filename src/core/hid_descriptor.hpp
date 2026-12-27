#pragma once

#include <cstdint>
#include <vector>

namespace geartune {

struct HidCollectionInfo {
    uint16_t usage_page = 0;
    uint16_t usage = 0;
    std::vector<uint8_t> report_ids;
};

// Parses top-level HID Application Collections and associated report IDs from
// a raw HID report descriptor without sending any traffic to the device.
std::vector<HidCollectionInfo> parse_hid_collections(const std::vector<uint8_t>& descriptor);

bool has_hid_collection(const std::vector<uint8_t>& descriptor,
                        uint16_t usage_page,
                        uint16_t usage,
                        uint8_t required_report_id = 0);

} // namespace geartune
