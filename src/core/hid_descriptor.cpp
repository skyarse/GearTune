#include "core/hid_descriptor.hpp"

#include <algorithm>

namespace geartune {

namespace {

uint32_t read_le_uint(const std::vector<uint8_t>& data, size_t offset, size_t size) {
    uint32_t value = 0;
    for (size_t i = 0; i < size && (offset + i) < data.size(); ++i) {
        value |= static_cast<uint32_t>(data[offset + i]) << (8 * i);
    }
    return value;
}

void push_unique(std::vector<uint8_t>& vec, uint8_t value) {
    if (value != 0 && std::find(vec.begin(), vec.end(), value) == vec.end()) {
        vec.push_back(value);
    }
}

} // namespace

std::vector<HidCollectionInfo> parse_hid_collections(const std::vector<uint8_t>& descriptor) {
    std::vector<HidCollectionInfo> collections;

    uint16_t current_usage_page = 0;
    std::vector<uint32_t> local_usages;
    int collection_depth = 0;
    int active_top_index = -1;

    size_t i = 0;
    while (i < descriptor.size()) {
        const uint8_t prefix = descriptor[i];

        // Long item format (0xFE): 1 byte data size + 1 byte long item tag + data.
        if (prefix == 0xFE) {
            if (i + 2 >= descriptor.size()) {
                break;
            }
            const size_t data_len = descriptor[i + 1];
            i += 3 + data_len;
            continue;
        }

        const uint8_t size_code = prefix & 0x03;
        const size_t data_size = (size_code == 3) ? 4 : size_code;
        const uint8_t item_type = (prefix >> 2) & 0x03;
        const uint8_t item_tag = (prefix >> 4) & 0x0F;

        if (i + 1 + data_size > descriptor.size()) {
            break;
        }

        const uint32_t value = read_le_uint(descriptor, i + 1, data_size);

        if (item_type == 1) { // Global item
            if (item_tag == 0x00) { // Usage Page
                current_usage_page = static_cast<uint16_t>(value & 0xFFFF);
            } else if (item_tag == 0x08) { // Report ID
                if (active_top_index >= 0 &&
                    static_cast<size_t>(active_top_index) < collections.size()) {
                    push_unique(collections[static_cast<size_t>(active_top_index)].report_ids,
                                static_cast<uint8_t>(value & 0xFF));
                }
            }
        } else if (item_type == 2) { // Local item
            if (item_tag == 0x00) { // Usage
                local_usages.push_back(value);
            }
        } else if (item_type == 0) { // Main item
            if (item_tag == 0x0A) { // Collection
                if (collection_depth == 0) {
                    HidCollectionInfo info;
                    info.usage_page = current_usage_page;
                    if (!local_usages.empty()) {
                        const uint32_t raw_usage = local_usages.front();
                        if (raw_usage > 0xFFFF) {
                            info.usage_page = static_cast<uint16_t>((raw_usage >> 16) & 0xFFFF);
                            info.usage = static_cast<uint16_t>(raw_usage & 0xFFFF);
                        } else {
                            info.usage = static_cast<uint16_t>(raw_usage & 0xFFFF);
                        }
                    }
                    collections.push_back(info);
                    active_top_index = static_cast<int>(collections.size()) - 1;
                }
                ++collection_depth;
            } else if (item_tag == 0x0C) { // End Collection
                if (collection_depth > 0) {
                    --collection_depth;
                }
                if (collection_depth == 0) {
                    active_top_index = -1;
                }
            }
            // Local items reset after every Main item per HID 1.11 spec.
            local_usages.clear();
        }

        i += 1 + data_size;
    }

    return collections;
}

bool has_hid_collection(const std::vector<uint8_t>& descriptor,
                        uint16_t usage_page,
                        uint16_t usage,
                        uint8_t required_report_id) {
    const auto collections = parse_hid_collections(descriptor);
    for (const auto& col : collections) {
        if (col.usage_page != usage_page || col.usage != usage) {
            continue;
        }
        if (required_report_id == 0) {
            return true;
        }
        if (col.report_ids.empty() ||
            std::find(col.report_ids.begin(), col.report_ids.end(), required_report_id) != col.report_ids.end()) {
            return true;
        }
    }
    return false;
}

} // namespace geartune
