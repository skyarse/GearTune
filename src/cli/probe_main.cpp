#include "core/device.hpp"
#include "core/hid_transport.hpp"
#include "core/json_export.hpp"
#include "drivers/compx/compx_driver.hpp"

#include <fstream>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    bool json_only = false;
    std::string out_file;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--json") {
            json_only = true;
        } else if (arg == "--out" && i + 1 < argc) {
            out_file = argv[++i];
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "GearTune Read-Only Hardware Probe (v0.1.0)\n"
                      << "Usage: geartune-probe [--json] [--out <file.json>]\n\n"
                      << "Reads identity, battery, and onboard settings from supported devices\n"
                      << "without writing anything to mouse memory or radio configuration.\n";
            return 0;
        }
    }

    geartune::DeviceManager manager;
    manager.register_driver(std::make_unique<geartune::compx::CompxDriver>(
        geartune::create_linux_hidraw_transport()));

    const auto snapshots = manager.probe_all_readonly();
    const std::string json = geartune::snapshots_to_diagnostic_json(snapshots);

    if (!out_file.empty()) {
        std::ofstream f(out_file);
        if (!f.is_open()) {
            std::cerr << "Error: cannot write to " << out_file << "\n";
            return 1;
        }
        f << json;
    }

    if (json_only) {
        std::cout << json;
        return 0;
    }

    std::cout << "=== GearTune Read-Only Probe (zero writes) ===\n";
    if (snapshots.empty()) {
        std::cout << "No supported CompX / ZAOPIN USB devices found.\n"
                  << "Connect your ZAOPIN Z2 Max receiver or cable and run again.\n";
        return 0;
    }

    for (const auto& d : snapshots) {
        std::cout << "\nDevice: " << d.identity.model_name
                  << " (" << d.identity.hidraw_path << ")\n";
        std::cout << "  State: " << geartune::link_state_code(d.link_state)
                  << " (" << d.status_detail << ")\n";
        if (d.link_state == geartune::LinkState::PermissionDenied) {
            std::cout << "  Fix on Fedora: install packaging/70-geartune.rules into "
                         "/etc/udev/rules.d/ and replug the receiver.\n";
            continue;
        }
        if (d.identity.cid && d.identity.mid) {
            std::cout << "  Identity: CID=" << static_cast<int>(*d.identity.cid)
                      << " MID=" << static_cast<int>(*d.identity.mid)
                      << " mode=" << geartune::connection_mode_code(d.identity.connection_mode) << "\n";
        }
        if (d.battery.percent) {
            std::cout << "  Battery: " << *d.battery.percent << "%"
                      << (d.battery.charging.value_or(false) ? " (charging)" : "");
            if (d.battery.voltage_mv) {
                std::cout << " " << *d.battery.voltage_mv << " mV";
            }
            std::cout << "\n";
        }
        if (d.settings.polling_rate_hz) {
            std::cout << "  Polling rate: " << *d.settings.polling_rate_hz << " Hz\n";
        }
        if (d.settings.lod_code) {
            std::cout << "  LOD: " << geartune::lod_label_mm(*d.settings.lod_code) << "\n";
        }
        if (d.settings.debounce_ms) {
            std::cout << "  Debounce: " << *d.settings.debounce_ms << " ms\n";
        }
        if (d.settings.sleep_timer_sec) {
            std::cout << "  Sleep timer: " << *d.settings.sleep_timer_sec << " s\n";
        }
        if (!d.settings.dpi_stages.empty()) {
            std::cout << "  DPI stages (active #"
                      << (d.settings.active_dpi_stage.value_or(0) + 1) << "): ";
            for (size_t i = 0; i < d.settings.dpi_stages.size(); ++i) {
                if (i > 0) std::cout << ", ";
                std::cout << d.settings.dpi_stages[i].x_dpi;
            }
            std::cout << "\n";
        }
        std::cout << "  Flash checksums: " << d.settings.valid_field_checksums
                  << " valid, " << d.settings.invalid_field_checksums << " invalid\n";
    }

    if (!out_file.empty()) {
        std::cout << "\nSaved full diagnostic JSON to: " << out_file << "\n";
    } else {
        std::cout << "\nTip: pass --out zaopin-z2-max-probe.json to save a full diagnostic backup.\n";
    }
    return 0;
}
