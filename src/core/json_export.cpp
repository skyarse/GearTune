#include "core/json_export.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <iomanip>
#include <sstream>

namespace geartune {

namespace {

std::string escape_json(const std::string& s) {
    std::ostringstream out;
    out << '"';
    for (unsigned char c : s) {
        switch (c) {
        case '"': out << "\\\""; break;
        case '\\': out << "\\\\"; break;
        case '\b': out << "\\b"; break;
        case '\f': out << "\\f"; break;
        case '\n': out << "\\n"; break;
        case '\r': out << "\\r"; break;
        case '\t': out << "\\t"; break;
        default:
            if (c < 0x20) {
                out << "\\u" << std::hex << std::setw(4) << std::setfill('0') << static_cast<int>(c) << std::dec;
            } else {
                out << static_cast<char>(c);
            }
            break;
        }
    }
    out << '"';
    return out.str();
}

std::string hex_u16(uint16_t v) {
    std::ostringstream out;
    out << "0x" << std::hex << std::uppercase << std::setw(4) << std::setfill('0') << v;
    return out.str();
}

std::string hex_bytes(const std::vector<uint8_t>& bytes) {
    std::ostringstream out;
    out << std::hex << std::uppercase << std::setfill('0');
    for (size_t i = 0; i < bytes.size(); ++i) {
        if (i > 0) {
            out << ' ';
        }
        out << std::setw(2) << static_cast<int>(bytes[i]);
    }
    return out.str();
}

std::string opt_int(const std::optional<int>& v) {
    return v.has_value() ? std::to_string(*v) : "null";
}

std::string opt_u8(const std::optional<uint8_t>& v) {
    return v.has_value() ? std::to_string(static_cast<int>(*v)) : "null";
}

std::string opt_bool(const std::optional<bool>& v) {
    if (!v.has_value()) {
        return "null";
    }
    return *v ? "true" : "false";
}

} // namespace

std::string connection_mode_code(ConnectionMode mode) {
    switch (mode) {
    case ConnectionMode::Wired1K: return "wired_1k";
    case ConnectionMode::Wired2K: return "wired_2k";
    case ConnectionMode::Wired4K: return "wired_4k";
    case ConnectionMode::Wired8K: return "wired_8k";
    case ConnectionMode::Wireless1K: return "wireless_1k";
    case ConnectionMode::Wireless2K: return "wireless_2k";
    case ConnectionMode::Wireless4K: return "wireless_4k";
    case ConnectionMode::Wireless8K: return "wireless_8k";
    case ConnectionMode::Unknown:
    default:
        return "unknown";
    }
}

std::string link_state_code(LinkState state) {
    switch (state) {
    case LinkState::Disconnected: return "disconnected";
    case LinkState::PermissionDenied: return "permission_denied";
    case LinkState::Sleeping: return "sleeping";
    case LinkState::Online: return "online";
    case LinkState::ProtocolMismatch: return "protocol_mismatch";
    case LinkState::Error:
    default:
        return "error";
    }
}

std::string lod_label_mm(int lod_code) {
    switch (lod_code) {
    case 3: return "0.7 mm";
    case 1: return "1.0 mm";
    case 2: return "2.0 mm";
    default: return "code " + std::to_string(lod_code);
    }
}

std::string sensor_mode_code_name(int mode_code) {
    switch (mode_code) {
    case 0: return "low_power";
    case 1: return "high_performance";
    case 10: return "corded";
    default: return "unknown_" + std::to_string(mode_code);
    }
}

std::string snapshots_to_diagnostic_json(const std::vector<DeviceSnapshot>& snapshots) {
    std::ostringstream out;
    out << "{\n";
    out << "  \"schema_version\": 2,\n";
    out << "  \"app\": \"GearTune\",\n";
    out << "  \"mode\": \"read_only_probe\",\n";
    out << "  \"backup_complete\": " << (has_complete_backup(snapshots) ? "true" : "false") << ",\n";
    out << "  \"devices\": [\n";

    for (size_t i = 0; i < snapshots.size(); ++i) {
        const auto& d = snapshots[i];
        out << "    {\n";
        out << "      \"driver_id\": " << escape_json(d.identity.driver_id) << ",\n";
        out << "      \"model_name\": " << escape_json(d.identity.model_name) << ",\n";
        out << "      \"sensor_name\": " << escape_json(d.identity.sensor_name) << ",\n";
        out << "      \"vendor_id\": " << escape_json(hex_u16(d.identity.vendor_id)) << ",\n";
        out << "      \"product_id\": " << escape_json(hex_u16(d.identity.product_id)) << ",\n";
        out << "      \"hidraw_path\": " << escape_json(d.identity.hidraw_path) << ",\n";
        out << "      \"cid\": " << opt_u8(d.identity.cid) << ",\n";
        out << "      \"mid\": " << opt_u8(d.identity.mid) << ",\n";
        out << "      \"device_type_code\": " << opt_u8(d.identity.device_type_code) << ",\n";
        out << "      \"connection_mode\": " << escape_json(connection_mode_code(d.identity.connection_mode)) << ",\n";
        out << "      \"mouse_firmware\": " << escape_json(d.identity.mouse_firmware) << ",\n";
        out << "      \"receiver_firmware\": " << escape_json(d.identity.receiver_firmware) << ",\n";
        out << "      \"exact_model_verified\": " << (d.identity.exact_model_verified ? "true" : "false") << ",\n";
        out << "      \"link_state\": " << escape_json(link_state_code(d.link_state)) << ",\n";
        out << "      \"read_only_enforced\": " << (d.read_only_enforced ? "true" : "false") << ",\n";
        out << "      \"status_detail\": " << escape_json(d.status_detail) << ",\n";
        out << "      \"battery\": {\n";
        out << "        \"percent\": " << opt_int(d.battery.percent) << ",\n";
        out << "        \"charging\": " << opt_bool(d.battery.charging) << ",\n";
        out << "        \"voltage_mv\": " << opt_int(d.battery.voltage_mv) << "\n";
        out << "      },\n";
        out << "      \"settings\": {\n";
        out << "        \"polling_rate_hz\": " << opt_int(d.settings.polling_rate_hz) << ",\n";
        out << "        \"dpi_stage_count\": " << opt_int(d.settings.dpi_stage_count) << ",\n";
        out << "        \"active_dpi_stage\": " << opt_int(d.settings.active_dpi_stage) << ",\n";
        out << "        \"lod_code\": " << opt_int(d.settings.lod_code) << ",\n";
        out << "        \"debounce_ms\": " << opt_int(d.settings.debounce_ms) << ",\n";
        out << "        \"motion_sync\": " << opt_bool(d.settings.motion_sync) << ",\n";
        out << "        \"angle_snapping\": " << opt_bool(d.settings.angle_snapping) << ",\n";
        out << "        \"ripple_control\": " << opt_bool(d.settings.ripple_control) << ",\n";
        out << "        \"sensor_mode_code\": " << opt_int(d.settings.sensor_mode_code) << ",\n";
        out << "        \"sleep_timer_sec\": " << opt_int(d.settings.sleep_timer_sec) << ",\n";
        out << "        \"peak_timeout_enabled\": " << opt_bool(d.settings.peak_timeout_enabled) << ",\n";
        out << "        \"peak_timeout_sec\": " << opt_int(d.settings.peak_timeout_sec) << ",\n";
        out << "        \"long_range_mode\": " << opt_bool(d.settings.long_range_mode) << ",\n";
        out << "        \"active_profile\": " << opt_int(d.settings.active_profile) << ",\n";
        out << "        \"led\": {\n";
        out << "          \"dpi_led_mode\": " << opt_int(d.settings.led.dpi_led_mode) << ",\n";
        out << "          \"dpi_led_brightness\": " << opt_int(d.settings.led.dpi_led_brightness) << ",\n";
        out << "          \"dpi_led_speed\": " << opt_int(d.settings.led.dpi_led_speed) << ",\n";
        out << "          \"dpi_led_enabled\": " << opt_bool(d.settings.led.dpi_led_enabled) << ",\n";
        out << "          \"led_off_delay_sec\": " << opt_int(d.settings.led.led_off_delay_sec) << ",\n";
        out << "          \"leds_off_while_moving\": " << opt_bool(d.settings.led.leds_off_while_moving) << "\n";
        out << "        },\n";
        out << "        \"dpi_stages\": [\n";
        for (size_t s = 0; s < d.settings.dpi_stages.size(); ++s) {
            const auto& st = d.settings.dpi_stages[s];
            out << "          {\"index\": " << st.index
                << ", \"x_dpi\": " << (st.has_dpi() ? std::to_string(st.x_dpi) : "null")
                << ", \"y_dpi\": " << (st.has_dpi() ? std::to_string(st.y_dpi) : "null")
                << ", \"rgb\": ";
            if (st.color_checksum_ok) {
                out << "[" << static_cast<int>(st.r) << ", " << static_cast<int>(st.g)
                    << ", " << static_cast<int>(st.b) << "]";
            } else {
                out << "null";
            }
            out << ", \"dpi_checksum_ok\": " << (st.dpi_checksum_ok ? "true" : "false")
                << ", \"color_checksum_ok\": " << (st.color_checksum_ok ? "true" : "false")
                << "}" << (s + 1 < d.settings.dpi_stages.size() ? "," : "") << "\n";
        }
        out << "        ],\n";
        out << "        \"buttons\": [\n";
        for (size_t b = 0; b < d.settings.buttons.size(); ++b) {
            const auto& btn = d.settings.buttons[b];
            out << "          {\"index\": " << btn.index
                << ", \"type\": " << static_cast<int>(btn.type)
                << ", \"param1\": " << static_cast<int>(btn.param1)
                << ", \"param2\": " << static_cast<int>(btn.param2)
                << ", \"checksum_ok\": " << (btn.checksum_ok ? "true" : "false")
                << ", \"action\": " << (btn.checksum_ok && !btn.action_code.empty()
                                            ? escape_json(btn.action_code) : "null")
                << "}" << (b + 1 < d.settings.buttons.size() ? "," : "") << "\n";
        }
        out << "        ],\n";
        out << "        \"valid_field_checksums\": " << d.settings.valid_field_checksums << ",\n";
        out << "        \"invalid_field_checksums\": " << d.settings.invalid_field_checksums << ",\n";
        out << "        \"raw_config_flash_hex\": " << escape_json(hex_bytes(d.settings.raw_config_flash)) << "\n";
        out << "      },\n";
        out << "      \"warnings\": [";
        for (size_t w = 0; w < d.warnings.size(); ++w) {
            if (w > 0) {
                out << ", ";
            }
            out << escape_json(d.warnings[w]);
        }
        out << "]\n";
        out << "    }" << (i + 1 < snapshots.size() ? "," : "") << "\n";
    }

    out << "  ]\n";
    out << "}\n";
    return out.str();
}

static bool write_json(int fd, std::string_view json) {
    while (!json.empty()) {
        const auto written = ::write(fd, json.data(), json.size());
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) return false;
        json.remove_prefix(static_cast<std::size_t>(written));
    }
    return ::fsync(fd) == 0;
}

ReportResult save_report(const std::string& path, std::string_view json, ReportMode mode) {
    if (mode == ReportMode::FillEmpty) {
        // A portal may create the destination first. Write only to that open inode,
        // never rename a partial report over a concurrent replacement.
        const int fd = ::open(path.c_str(), O_WRONLY | O_APPEND | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) return ReportResult::Failed;
        struct stat target{}, current{};
        auto result = ReportResult::Occupied;
        if (::flock(fd, LOCK_EX | LOCK_NB) == 0 && ::fstat(fd, &target) == 0 &&
            S_ISREG(target.st_mode) && target.st_size == 0 && target.st_nlink == 1) {
            if (!write_json(fd, json)) {
                result = ReportResult::Failed;
            } else if (::lstat(path.c_str(), &current) == 0 && current.st_dev == target.st_dev &&
                       current.st_ino == target.st_ino) {
                result = ReportResult::Saved;
            }
        }
        return ::close(fd) == 0 ? result : ReportResult::Failed;
    }

    struct stat target{};
    if (::lstat(path.c_str(), &target) == 0) {
        if (!S_ISREG(target.st_mode)) return ReportResult::Failed;
        if (mode == ReportMode::Create) return ReportResult::Occupied;
    } else if (errno != ENOENT) {
        return ReportResult::Failed;
    }

    std::string temp = path + ".XXXXXX";
    const int fd = ::mkstemp(temp.data());
    if (fd < 0) return ReportResult::Failed;
    const bool saved = write_json(fd, json);
    const bool closed = ::close(fd) == 0;
    auto result = ReportResult::Failed;
    if (saved && closed) {
        const auto flags = mode == ReportMode::Replace ? 0 : RENAME_NOREPLACE;
        if (::renameat2(AT_FDCWD, temp.c_str(), AT_FDCWD, path.c_str(), flags) == 0)
            return ReportResult::Saved;
        if (errno == EEXIST) result = ReportResult::Occupied;
    }
    ::unlink(temp.c_str());
    return result;
}

} // namespace geartune
