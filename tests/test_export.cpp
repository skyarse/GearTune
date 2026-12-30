#include "core/json_export.hpp"

#include <cassert>

int main() {
    using namespace geartune;
    assert(!has_complete_backup({}));
    DeviceSnapshot device;
    device.link_state = LinkState::Online;
    device.identity.exact_model_verified = true;
    auto& settings = device.settings;
    settings.raw_config_flash.resize(MouseSettingsSnapshot::core_flash_bytes, 0x55);
    settings.valid_field_checksums = 1;
    assert(!has_complete_backup({device}));
    settings.active_profile = 0;
    assert(!has_complete_backup({device}));
    settings.profile_verified = true;
    assert(has_complete_backup({device}));
    assert(snapshots_to_diagnostic_json({device}).find("\"backup_complete\": true") != std::string::npos);

    auto incomplete = device;
    incomplete.settings.raw_config_flash.pop_back();
    assert(!has_complete_backup({device, incomplete}));
    incomplete = device;
    incomplete.warnings.push_back("driver_deactivation_unconfirmed");
    assert(!has_complete_backup({incomplete}));
    incomplete = device;
    incomplete.identity.exact_model_verified = false;
    assert(!has_complete_backup({incomplete}));

    settings.invalid_field_checksums = 3;
    settings.dpi_stages.push_back({.x_dpi = 50, .y_dpi = 50});
    settings.dpi_stages.push_back({.dpi_checksum_ok = true, .color_checksum_ok = true});
    settings.buttons.push_back({.action_code = "disabled"});
    const auto json = snapshots_to_diagnostic_json({device});
    assert(json.find("\"backup_complete\": false") != std::string::npos);
    assert(json.find("\"x_dpi\": null, \"y_dpi\": null, \"rgb\": null") != std::string::npos);
    assert(json.find("\"x_dpi\": null, \"y_dpi\": null, \"rgb\": [0, 0, 0]") != std::string::npos);
    assert(json.find("\"action\": null") != std::string::npos);
    assert(json.find("\"raw_config_flash_hex\": \"55 55") != std::string::npos);
}
