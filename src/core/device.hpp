#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace geartune {

enum class DeviceKind {
    Mouse,
    Headset,
};

enum class ConnectionMode {
    Unknown,
    Wired1K,
    Wired2K,
    Wired4K,
    Wired8K,
    Wireless1K,
    Wireless2K,
    Wireless4K,
    Wireless8K,
};

enum class LinkState {
    Disconnected,
    PermissionDenied,
    Sleeping,
    Online,
    ProtocolMismatch,
    Error,
};

struct DpiStage {
    int index = 0;
    int x_dpi = 0;
    int y_dpi = 0;
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    bool dpi_checksum_ok = false;
    bool color_checksum_ok = false;

    bool has_dpi() const { return dpi_checksum_ok && x_dpi > 0 && y_dpi > 0; }
};

struct ButtonBinding {
    int index = 0;
    uint8_t type = 0;
    uint8_t param1 = 0;
    uint8_t param2 = 0;
    bool checksum_ok = false;
    std::string action_code;
};

struct BatteryStatus {
    std::optional<int> percent;
    std::optional<bool> charging;
    std::optional<int> voltage_mv;
};

struct LedSettings {
    std::optional<int> dpi_led_mode;
    std::optional<int> dpi_led_brightness;
    std::optional<int> dpi_led_speed;
    std::optional<bool> dpi_led_enabled;
    std::optional<int> led_off_delay_sec;
    std::optional<bool> leds_off_while_moving;
};

struct MouseSettingsSnapshot {
    std::optional<int> polling_rate_hz;
    std::optional<int> dpi_stage_count;
    std::optional<int> active_dpi_stage;
    std::vector<DpiStage> dpi_stages;

    std::optional<int> lod_code; // 3 = 0.7mm, 1 = 1.0mm, 2 = 2.0mm on PAW3950
    std::optional<int> debounce_ms;
    std::optional<bool> motion_sync;
    std::optional<bool> angle_snapping;
    std::optional<bool> ripple_control;

    std::optional<int> sensor_mode_code; // 0 = LP, 1 = HP, 10 = Corded
    std::optional<int> sleep_timer_sec;
    std::optional<bool> peak_timeout_enabled;
    std::optional<int> peak_timeout_sec;
    std::optional<bool> long_range_mode;
    std::optional<int> active_profile;
    bool profile_verified = false;

    LedSettings led;
    std::vector<ButtonBinding> buttons;

    // Raw read-only flash block [0x0000..0x00BF] for hardware verification and backups.
    static constexpr std::size_t core_flash_bytes = 0xC0;
    std::vector<uint8_t> raw_config_flash;
    int valid_field_checksums = 0;
    int invalid_field_checksums = 0;
};

struct DeviceIdentity {
    std::string driver_id;
    std::string model_name;
    std::string sensor_name;
    DeviceKind kind = DeviceKind::Mouse;
    uint16_t vendor_id = 0;
    uint16_t product_id = 0;
    std::string hidraw_path;
    std::optional<uint8_t> cid;
    std::optional<uint8_t> mid;
    std::optional<uint8_t> device_type_code;
    ConnectionMode connection_mode = ConnectionMode::Unknown;
    std::string mouse_firmware;
    std::string receiver_firmware;
    bool exact_model_verified = false;
};

struct DeviceSnapshot {
    DeviceIdentity identity;
    LinkState link_state = LinkState::Disconnected;
    bool read_only_enforced = true;
    BatteryStatus battery;
    MouseSettingsSnapshot settings;
    std::string status_detail;
    std::vector<std::string> warnings;

    bool complete() const {
        return link_state == LinkState::Online && identity.exact_model_verified &&
               settings.profile_verified && settings.active_profile.has_value() &&
               settings.raw_config_flash.size() == MouseSettingsSnapshot::core_flash_bytes &&
               settings.valid_field_checksums > 0 && settings.invalid_field_checksums == 0 &&
               warnings.empty();
    }
};

inline bool has_complete_backup(const std::vector<DeviceSnapshot>& snapshots) {
    return !snapshots.empty() && std::all_of(snapshots.begin(), snapshots.end(),
                                            [](const auto& device) { return device.complete(); });
}

class DeviceDriver {
public:
    virtual ~DeviceDriver() = default;
    virtual std::string driver_id() const = 0;
    virtual std::string display_name() const = 0;
    virtual std::vector<DeviceSnapshot> probe_all_readonly() const = 0;
};

class DeviceManager {
public:
    void register_driver(std::unique_ptr<DeviceDriver> driver) {
        drivers_.push_back(std::move(driver));
    }

    std::vector<DeviceSnapshot> probe_all_readonly() const {
        std::vector<DeviceSnapshot> results;
        for (const auto& driver : drivers_) {
            auto found = driver->probe_all_readonly();
            results.insert(results.end(),
                           std::make_move_iterator(found.begin()),
                           std::make_move_iterator(found.end()));
        }
        return results;
    }

private:
    std::vector<std::unique_ptr<DeviceDriver>> drivers_;
};

std::string connection_mode_code(ConnectionMode mode);
std::string link_state_code(LinkState state);
std::string lod_label_mm(int lod_code);
std::string sensor_mode_code_name(int mode_code);

} // namespace geartune
