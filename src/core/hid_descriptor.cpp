#include "core/hid_descriptor.hpp"

#include <cstddef>
#include <optional>

namespace geartune {

namespace {

struct GlobalItems {
    uint16_t usage_page = 0;
    uint8_t report_id = 0;
    uint32_t report_size = 0;
    uint32_t report_count = 0;
};

} // namespace

std::vector<HidCollectionInfo> parse_hid_collections(const std::vector<uint8_t>& descriptor) {
    std::vector<HidCollectionInfo> collections;
    GlobalItems globals;
    std::vector<GlobalItems> stack;
    std::optional<uint32_t> first_usage;
    size_t depth = 0;
    HidCollectionInfo* active = nullptr;

    size_t i = 0;
    while (i < descriptor.size()) {
        const uint8_t prefix = descriptor[i++];

        // Long item format (0xFE): 1 byte data size + 1 byte long item tag + data.
        if (prefix == 0xFE) {
            if (descriptor.size() - i < 2 || descriptor[i] > descriptor.size() - i - 2) {
                return {};
            }
            i += 2 + descriptor[i];
            continue;
        }

        const uint8_t size_code = prefix & 0x03;
        const size_t data_size = (size_code == 3) ? 4 : size_code;
        if (descriptor.size() - i < data_size) {
            return {};
        }
        uint32_t value = 0;
        for (size_t byte = 0; byte < data_size; ++byte) {
            value |= static_cast<uint32_t>(descriptor[i++]) << (8 * byte);
        }

        // Report ID, count and size are global state, even across collections.
        switch (prefix & 0xFC) {
        case 0x04: // Usage Page
            if (value > UINT16_MAX) {
                return {};
            }
            globals.usage_page = static_cast<uint16_t>(value);
            break;
        case 0x74: // Report Size
            globals.report_size = value;
            break;
        case 0x84: // Report ID
            if (value == 0 || value > UINT8_MAX) {
                return {};
            }
            globals.report_id = static_cast<uint8_t>(value);
            break;
        case 0x94: // Report Count
            globals.report_count = value;
            break;
        case 0xA4: // Push
            stack.push_back(globals);
            break;
        case 0xB4: // Pop
            if (stack.empty()) {
                return {};
            }
            globals = stack.back();
            stack.pop_back();
            break;
        case 0x08: // Usage
            if (!first_usage) {
                first_usage = data_size == 4 ? value : (uint32_t{globals.usage_page} << 16) | value;
            }
            break;
        case 0xA0: // Collection
            if (depth == 0 && value == 1 && first_usage) {
                active = &collections.emplace_back();
                active->usage_page = static_cast<uint16_t>(*first_usage >> 16);
                active->usage = static_cast<uint16_t>(*first_usage);
            }
            ++depth;
            break;
        case 0xC0: // End Collection
            if (depth == 0) {
                return {};
            }
            if (--depth == 0) {
                active = nullptr;
            }
            break;
        case 0x80: // Input
        case 0x90: // Output
            if (active) {
                auto& report = active->reports[globals.report_id];
                auto& bits = (prefix & 0x10) ? report.output_bits : report.input_bits;
                const uint64_t field_bits = uint64_t{globals.report_size} * globals.report_count;
                if (field_bits > UINT32_MAX - bits) {
                    return {};
                }
                bits += static_cast<uint32_t>(field_bits);
            }
            break;
        }
        // Local items reset after every Main item per HID 1.11 spec.
        if ((prefix & 0x0C) == 0) {
            first_usage.reset();
        }
    }

    if (depth != 0 || !stack.empty()) {
        return {};
    }
    return collections;
}

bool has_hid_collection(const std::vector<uint8_t>& descriptor,
                        uint16_t usage_page,
                        uint16_t usage,
                        uint8_t required_report_id,
                        uint32_t required_payload_bytes) {
    for (const auto& col : parse_hid_collections(descriptor)) {
        if (col.usage_page != usage_page || col.usage != usage) {
            continue;
        }
        if (required_report_id == 0 && required_payload_bytes == 0) {
            return true;
        }
        const auto it = col.reports.find(required_report_id);
        if (it == col.reports.end()) {
            continue;
        }
        const auto& report = it->second;
        const uint64_t bits = uint64_t{required_payload_bytes} * 8;
        if (report.input_bits && report.output_bits &&
            (!bits || (report.input_bits == bits && report.output_bits == bits))) {
            return true;
        }
    }
    return false;
}

} // namespace geartune
