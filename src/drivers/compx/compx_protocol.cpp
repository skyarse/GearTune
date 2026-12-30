#include "drivers/compx/compx_protocol.hpp"

#include <iomanip>
#include <sstream>

namespace geartune::compx {

namespace {

constexpr ModelCatalogEntry kZaopinModels[] = {
    {7, 1, "ZAOPIN Z1 Pro", "PAW3395", true},
    {7, 2, "ZAOPIN Z2", "PAW3395", true},
    {7, 3, "ZAOPIN Z2 Mini", "PAW3395", true},
    {7, 4, "ZAOPIN Z1 Pro Max", "PAW3950", true},
    {7, 5, "ZAOPIN Z2 Max", "PAW3950", true},
    {7, 6, "ZAOPIN Z2 Mini Max", "PAW3950", true},
    {7, 9, "ZAOPIN Z11", "PAW3311", false},
    {7, 11, "ZAOPIN Z2", "PAW3395", true},
    // MID 14 supports direct reads. Keep temporary PC driver mode disabled.
    {.cid = 7, .mid = 14, .name = "ZAOPIN Z2 Max", .sensor = "PAW3950",
     .supports_paw3950_dpi = true, .allow_driver_activation = false},
};

bool is_safe_flash_write_range(uint16_t addr, size_t len) {
    if (len == 0 || len > 10) {
        return false;
    }
    const uint32_t end = static_cast<uint32_t>(addr) + static_cast<uint32_t>(len);
    // Allow only documented user-settings, shortcut, and macro regions.
    const bool in_core = (end <= kCoreFlashBytes);
    const bool in_shortcuts = (addr >= 0x0100 && end <= 0x0300);
    const bool in_macros = (addr >= 0x0300 && end <= 0x1B00);
    return in_core || in_shortcuts || in_macros;
}

} // namespace

bool is_known_zaopin_pid(uint16_t product_id) {
    switch (product_id) {
    case 0xF517: // ZAOPIN Z2 Max 8K receiver
    case 0xF524:
    case 0xF50D:
    case 0xF527:
    case 0xF526:
    case 0xF50F:
    case 0xF511:
    case 0xF5D5:
        return true;
    default:
        return false;
    }
}

bool is_command_forbidden(uint8_t cmd) {
    switch (cmd) {
    // NOTE: 0x07 always targets the live profile. Keep it blocked until the
    // device can guarantee a write to the requested profile.
    case kCmdWriteFlash:
    case kCmdSetProfile:
    case kCmdForbiddenPairing:
    case kCmdForbiddenPairingStatus:
    case kCmdForbiddenFactoryReset:
    case kCmdForbiddenSetVidPid:
    case kCmdForbiddenSetUsbString:
    case kCmdForbiddenEnterDfu:
    case kCmdForbiddenEnterMtkTest:
        return true;
    default:
        return false;
    }
}

bool is_command_readonly(uint8_t cmd) {
    switch (cmd) {
    case kCmdHandshake:
    case kCmdPcDriverStatus:
    case kCmdMouseOnline:
    case kCmdBattery:
    case kCmdReadFlash:
    case kCmdGetProfile:
    case kCmdReadIds:
    case kCmdFirmwareVersion:
    case kCmdGetDongleRgb:
    case kCmdGetLongRange:
    case kCmdReceiverFirmware:
        return true;
    default:
        return false;
    }
}

uint8_t compute_packet_checksum(const Packet& packet) {
    uint8_t sum = 0;
    for (size_t i = 0; i < kPacketSize - 1; ++i) {
        sum = static_cast<uint8_t>(sum + packet[i]);
    }
    return static_cast<uint8_t>(kChecksumTarget - sum);
}

bool validate_reply_packet(const std::vector<uint8_t>& raw, const Packet& request) {
    if (raw.size() != kPacketSize) {
        return false;
    }
    if (raw[0] != kReportId || raw[1] != request[1] || raw[2] != 0 || raw[5] > 10) {
        return false;
    }
    // A delayed reply to a previous chunk can have a perfectly valid checksum.
    if (request[1] == kCmdReadFlash &&
        (raw[3] != request[3] || raw[4] != request[4] || raw[5] != request[5])) {
        return false;
    }
    if (request[1] == kCmdPcDriverStatus && !verify_write_echo(request, raw)) {
        return false;
    }
    uint8_t sum = 0;
    for (uint8_t b : raw) {
        sum = static_cast<uint8_t>(sum + b);
    }
    return sum == kChecksumTarget;
}

std::optional<Packet> build_request_packet(uint8_t cmd,
                                           uint16_t addr,
                                           const std::vector<uint8_t>& data,
                                           bool allow_writes) {
    if (is_command_forbidden(cmd)) {
        return std::nullopt;
    }
    if (cmd == kCmdWriteFlash) {
        if (!allow_writes || !is_safe_flash_write_range(addr, data.size())) {
            return std::nullopt;
        }
    } else if (!is_command_readonly(cmd)) {
        return std::nullopt;
    }
    if (data.size() > 10) {
        return std::nullopt;
    }

    Packet packet{};
    packet[0] = kReportId;
    packet[1] = cmd;
    packet[2] = 0;
    packet[3] = static_cast<uint8_t>((addr >> 8) & 0xFF);
    packet[4] = static_cast<uint8_t>(addr & 0xFF);
    packet[5] = static_cast<uint8_t>(data.size());
    for (size_t i = 0; i < data.size(); ++i) {
        packet[6 + i] = data[i];
    }
    packet[16] = compute_packet_checksum(packet);
    return packet;
}

std::optional<Packet> build_handshake_packet(uint32_t nonce) {
    std::vector<uint8_t> payload(8, 0);
    payload[0] = static_cast<uint8_t>(nonce & 0xFF);
    payload[1] = static_cast<uint8_t>((nonce >> 8) & 0xFF);
    payload[2] = static_cast<uint8_t>((nonce >> 16) & 0xFF);
    payload[3] = static_cast<uint8_t>((nonce >> 24) & 0xFF);
    return build_request_packet(kCmdHandshake, 0, payload, false);
}

std::optional<Packet> build_read_flash_packet(uint16_t addr, uint8_t len) {
    if (len == 0 || len > 10) {
        return std::nullopt;
    }
    Packet packet{};
    packet[0] = kReportId;
    packet[1] = kCmdReadFlash;
    packet[2] = 0;
    packet[3] = static_cast<uint8_t>((addr >> 8) & 0xFF);
    packet[4] = static_cast<uint8_t>(addr & 0xFF);
    packet[5] = len;
    packet[16] = compute_packet_checksum(packet);
    return packet;
}

std::optional<Packet> build_write_flash_packet(uint16_t addr,
                                               const std::vector<uint8_t>& data,
                                               bool allow_writes) {
    return build_request_packet(kCmdWriteFlash, addr, data, allow_writes);
}

bool verify_write_echo(const Packet& sent, const std::vector<uint8_t>& received) {
    if (received.size() != kPacketSize) {
        return false;
    }
    for (size_t i = 0; i < kPacketSize; ++i) {
        if (sent[i] != received[i]) {
            return false;
        }
    }
    return true;
}

bool matches_z2_max_8k(const DeviceIdentity& id) {
    return id.vendor_id == kVendorId && id.product_id == 0xF517 &&
           id.device_type_code == 5 && id.connection_mode == ConnectionMode::Wireless8K &&
           id.cid == 7 && (id.mid == 5 || id.mid == 14);
}

std::optional<ModelCatalogEntry> lookup_zaopin_model(const DeviceIdentity& id) {
    for (auto entry : kZaopinModels) {
        if (entry.cid == id.cid && entry.mid == id.mid) {
            // MID 14 was identified as a Z2 Max only with the 8K receiver.
            if (entry.mid == 14 && !matches_z2_max_8k(id)) {
                entry.name = "ZAOPIN (MID 14)";
                entry.exact_model_verified = false;
            }
            return entry;
        }
    }
    return std::nullopt;
}

ConnectionMode decode_connection_mode(uint8_t device_type_code) {
    switch (device_type_code) {
    case 0: return ConnectionMode::Wireless1K;
    case 1: return ConnectionMode::Wireless4K;
    case 2: return ConnectionMode::Wired1K;
    case 3: return ConnectionMode::Wired8K;
    case 4: return ConnectionMode::Wireless2K;
    case 5: return ConnectionMode::Wireless8K;
    case 6: return ConnectionMode::Wired2K;
    case 7: return ConnectionMode::Wired4K;
    default: return ConnectionMode::Unknown;
    }
}

std::string format_firmware_version(uint8_t hi, uint8_t lo, int base) {
    std::ostringstream out;
    out << std::setbase(base) << static_cast<int>(hi) << '.'
        << std::setw(2) << std::setfill('0') << static_cast<int>(lo);
    return out.str();
}

bool verify_group_checksum(const uint8_t* bytes, size_t len) {
    uint8_t sum = 0;
    for (size_t i = 0; i < len; ++i) {
        sum = static_cast<uint8_t>(sum + bytes[i]);
    }
    return sum == kChecksumTarget;
}

std::array<uint8_t, 2> encode_checked_pair(uint8_t value) {
    return {value, static_cast<uint8_t>(kChecksumTarget - value)};
}

std::optional<int> decode_polling_rate_hz(uint8_t code) {
    switch (code) {
    case 0x01: return 1000;
    case 0x02: return 500;
    case 0x04: return 250;
    case 0x08: return 125;
    case 0x10: return 2000;
    case 0x20: return 4000;
    case 0x40: return 8000;
    default: return std::nullopt;
    }
}

std::optional<uint8_t> encode_polling_rate_code(int hz) {
    switch (hz) {
    case 125: return 0x08;
    case 250: return 0x04;
    case 500: return 0x02;
    case 1000: return 0x01;
    case 2000: return 0x10;
    case 4000: return 0x20;
    case 8000: return 0x40;
    default: return std::nullopt;
    }
}

DecodedDpi decode_paw3950_dpi(const uint8_t bytes[4]) {
    DecodedDpi result;
    result.checksum_ok = verify_group_checksum(bytes, 4);
    const uint8_t x = bytes[0];
    const uint8_t y = bytes[1];
    const uint8_t ex = bytes[2];

    const int x_hi = (ex >> 2) & 0x03;
    const int y_hi = (ex >> 6) & 0x03;
    const int x_raw = static_cast<int>(x) | (x_hi << 8);
    const int y_raw = static_cast<int>(y) | (y_hi << 8);

    const bool x_step_100 = (ex & 0x02) != 0;
    const bool y_step_100 = (ex & 0x20) != 0;
    const bool x_double = (ex & 0x01) != 0;
    const bool y_double = (ex & 0x10) != 0;

    int x_val = (x_raw + 1) * (x_step_100 ? 100 : 50);
    int y_val = (y_raw + 1) * (y_step_100 ? 100 : 50);
    if (x_double) {
        x_val *= 2;
    }
    if (y_double) {
        y_val *= 2;
    }

    result.x_dpi = x_val;
    result.y_dpi = y_val;
    return result;
}

std::optional<std::array<uint8_t, 4>> encode_paw3950_dpi(int x_dpi, int y_dpi) {
    if (x_dpi < 50 || x_dpi > 30000 || y_dpi < 50 || y_dpi > 30000) {
        return std::nullopt;
    }
    if (x_dpi % 50 != 0 || y_dpi % 50 != 0) {
        return std::nullopt;
    }
    const int x_raw = (x_dpi / 50) - 1;
    const int y_raw = (y_dpi / 50) - 1;
    const uint8_t x = static_cast<uint8_t>(x_raw & 0xFF);
    const uint8_t y = static_cast<uint8_t>(y_raw & 0xFF);
    const uint8_t ex = static_cast<uint8_t>(((x_raw >> 8) << 2) | ((y_raw >> 8) << 6));
    const uint8_t ck = static_cast<uint8_t>(kChecksumTarget - static_cast<uint8_t>(x + y + ex));
    return std::array<uint8_t, 4>{x, y, ex, ck};
}

std::string describe_button_action(uint8_t type, uint8_t p1, uint8_t p2) {
    switch (type) {
    case 0: return "disabled";
    case 1:
        switch (p1) {
        case 0x01: return "mouse_left";
        case 0x02: return "mouse_right";
        case 0x04: return "mouse_middle";
        case 0x08: return "mouse_back";
        case 0x10: return "mouse_forward";
        default: return "mouse_button_" + std::to_string(p1);
        }
    case 2:
        switch (p1) {
        case 1: return "dpi_cycle";
        case 2: return "dpi_up";
        case 3: return "dpi_down";
        default: return "dpi_action_" + std::to_string(p1);
        }
    case 3:
        return (p1 == 1) ? "scroll_left" : (p1 == 2 ? "scroll_right" : "scroll_horiz_" + std::to_string(p1));
    case 4:
        return "fire_key_" + std::to_string(p1) + "ms_x" + std::to_string(p2);
    case 5:
        return "shortcut_slot";
    case 6:
        return "macro_slot_" + std::to_string(p1);
    case 7:
        return "polling_rate_cycle";
    case 8:
        return "lighting_toggle";
    case 9:
        return "profile_switch";
    case 10:
        return "dpi_lock_" + std::to_string((static_cast<int>(p1) + 1) * 50);
    case 11:
        return (p1 == 1) ? "scroll_up" : (p1 == 2 ? "scroll_down" : "scroll_vert_" + std::to_string(p1));
    default:
        return "custom_" + std::to_string(type) + "_" + std::to_string(p1);
    }
}

MouseSettingsSnapshot decode_core_flash(const std::vector<uint8_t>& flash, bool paw3950_dpi) {
    MouseSettingsSnapshot out;
    out.raw_config_flash = flash;
    if (flash.size() < kCoreFlashBytes) {
        return out;
    }

    auto read_pair = [&](size_t offset) -> std::optional<uint8_t> {
        if (offset + 1 >= flash.size()) {
            return std::nullopt;
        }
        if (verify_group_checksum(&flash[offset], 2)) {
            ++out.valid_field_checksums;
            return flash[offset];
        }
        ++out.invalid_field_checksums;
        return std::nullopt;
    };

    if (auto poll_code = read_pair(0x00)) {
        out.polling_rate_hz = decode_polling_rate_hz(*poll_code);
    }
    if (auto stage_count = read_pair(0x02)) {
        if (*stage_count >= 1 && *stage_count <= 8) {
            out.dpi_stage_count = static_cast<int>(*stage_count);
        }
    }
    const int stages_to_decode = out.dpi_stage_count.value_or(0);
    if (auto active_stage = read_pair(0x04); active_stage && *active_stage < stages_to_decode) {
        out.active_dpi_stage = static_cast<int>(*active_stage);
    }
    if (auto lod = read_pair(0x0A)) {
        out.lod_code = static_cast<int>(*lod);
    }

    for (int i = 0; i < stages_to_decode; ++i) {
        DpiStage stage;
        stage.index = i;
        const size_t dpi_off = 0x0C + static_cast<size_t>(i) * 4;
        const size_t col_off = 0x2C + static_cast<size_t>(i) * 4;

        if (paw3950_dpi) {
            const DecodedDpi d = decode_paw3950_dpi(&flash[dpi_off]);
            stage.dpi_checksum_ok = d.checksum_ok;
            if (d.checksum_ok) {
                stage.x_dpi = d.x_dpi;
                stage.y_dpi = d.y_dpi;
            }
        } else {
            stage.dpi_checksum_ok = verify_group_checksum(&flash[dpi_off], 4);
        }
        if (stage.dpi_checksum_ok) {
            ++out.valid_field_checksums;
        } else {
            ++out.invalid_field_checksums;
        }

        stage.color_checksum_ok = verify_group_checksum(&flash[col_off], 4);
        if (stage.color_checksum_ok) {
            stage.r = flash[col_off];
            stage.g = flash[col_off + 1];
            stage.b = flash[col_off + 2];
            ++out.valid_field_checksums;
        } else {
            ++out.invalid_field_checksums;
        }

        out.dpi_stages.push_back(stage);
    }

    if (auto v = read_pair(0x4C)) { out.led.dpi_led_mode = static_cast<int>(*v); }
    if (auto v = read_pair(0x4E)) { out.led.dpi_led_brightness = static_cast<int>(*v); }
    if (auto v = read_pair(0x50)) { out.led.dpi_led_speed = static_cast<int>(*v); }
    if (auto v = read_pair(0x52)) { out.led.dpi_led_enabled = (*v != 0); }

    // First 6 physical buttons (Left, Right, Middle, Back, Forward, DPI/Bottom).
    for (int i = 0; i < 6; ++i) {
        const size_t off = 0x60 + static_cast<size_t>(i) * 4;
        ButtonBinding binding;
        binding.index = i;
        binding.type = flash[off];
        binding.param1 = flash[off + 1];
        binding.param2 = flash[off + 2];
        binding.checksum_ok = verify_group_checksum(&flash[off], 4);
        if (binding.checksum_ok) {
            // NOTE: PAW3311 uses a sensor-specific DPI table, including for DPI lock.
            if (paw3950_dpi || binding.type != 10) {
                binding.action_code = describe_button_action(binding.type, binding.param1, binding.param2);
            }
            ++out.valid_field_checksums;
        } else {
            ++out.invalid_field_checksums;
        }
        out.buttons.push_back(std::move(binding));
    }

    if (auto v = read_pair(0xA9)) { out.debounce_ms = static_cast<int>(*v); }
    if (auto v = read_pair(0xAB)) { out.motion_sync = (*v != 0); }
    if (auto v = read_pair(0xAD)) { out.led.led_off_delay_sec = static_cast<int>(*v) * 10; }
    if (auto v = read_pair(0xAF)) { out.angle_snapping = (*v != 0); }
    if (auto v = read_pair(0xB1)) { out.ripple_control = (*v != 0); }
    if (auto v = read_pair(0xB3)) { out.led.leds_off_while_moving = (*v != 0); }
    if (auto v = read_pair(0xB5)) { out.peak_timeout_enabled = (*v != 0); }
    if (auto v = read_pair(0xB7)) { out.peak_timeout_sec = static_cast<int>(*v) * 10; }
    if (auto v = read_pair(0xB9)) { out.sensor_mode_code = static_cast<int>(*v); }
    if (auto v = read_pair(0xBB)) { out.sleep_timer_sec = static_cast<int>(*v); }

    return out;
}

} // namespace geartune::compx
