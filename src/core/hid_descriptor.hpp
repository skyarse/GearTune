#pragma once

#include <cstdint>
#include <map>
#include <vector>

namespace geartune {

struct HidReportInfo {
    uint32_t input_bits = 0;
    uint32_t output_bits = 0;
};

struct HidCollectionInfo {
    uint16_t usage_page = 0;
    uint16_t usage = 0;
    std::map<uint8_t, HidReportInfo> reports;
};

// Parses top-level HID Application Collections and associated report IDs from
// a raw HID report descriptor without sending any traffic to the device.
std::vector<HidCollectionInfo> parse_hid_collections(const std::vector<uint8_t>& descriptor);

// A numbered report must support both directions. Payload bytes exclude the ID.
bool has_hid_collection(const std::vector<uint8_t>& descriptor,
                        uint16_t usage_page,
                        uint16_t usage,
                        uint8_t required_report_id = 0,
                        uint32_t required_payload_bytes = 0);

} // namespace geartune
