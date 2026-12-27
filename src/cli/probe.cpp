#include "cli/probe.hpp"
#include "core/device.hpp"
#include "core/hid_transport.hpp"
#include "core/json_export.hpp"
#include "drivers/compx/compx_driver.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <iostream>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>

namespace geartune {
namespace {

bool save_report(const std::string& path, std::string_view json, bool complete) {
    struct stat target{};
    if (::lstat(path.c_str(), &target) == 0) {
        if (!S_ISREG(target.st_mode)) {
            std::cerr << "Expected a regular file: " << path << "\n";
            return false;
        }
        if (!complete) {
            std::cerr << "Incomplete report. Choose a new filename to preserve " << path << "\n";
            return false;
        }
    } else if (errno != ENOENT) {
        return false;
    }

    std::string temp = path + ".XXXXXX";
    const int fd = ::mkstemp(temp.data());
    if (fd < 0) return false;

    while (!json.empty()) {
        const auto written = ::write(fd, json.data(), json.size());
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) break;
        json.remove_prefix(static_cast<std::size_t>(written));
    }
    const bool saved = json.empty() && ::fsync(fd) == 0;
    const bool closed = ::close(fd) == 0;
    // Keep an incomplete report from replacing a file created after lstat().
    if (saved && closed && ::renameat2(AT_FDCWD, temp.c_str(), AT_FDCWD, path.c_str(),
                                      complete ? 0 : RENAME_NOREPLACE) == 0) {
        return true;
    }
    ::unlink(temp.c_str());
    return false;
}

void print_devices(const std::vector<DeviceSnapshot>& snapshots) {
    std::cout << "=== GearTune Read-Only Probe (zero flash writes) ===\n";
    if (snapshots.empty()) {
        std::cout << "No supported CompX / ZAOPIN USB devices found.\n"
                  << "Connect your ZAOPIN Z2 Max receiver or cable and run again.\n";
        return;
    }

    for (const auto& d : snapshots) {
        std::cout << "\nDevice: " << d.identity.model_name
                  << " (" << d.identity.hidraw_path << ")\n";
        std::cout << "  State: " << link_state_code(d.link_state)
                  << " (" << d.status_detail << ")\n";
        for (const auto& warning : d.warnings) {
            std::cout << "  Warning: " << warning << "\n";
        }
        if (d.link_state == LinkState::PermissionDenied) {
            std::cout << "  Fix on Fedora: install packaging/70-geartune.rules into "
                         "/etc/udev/rules.d/ and replug the receiver.\n";
            continue;
        }
        if (d.identity.cid && d.identity.mid) {
            std::cout << "  Identity: CID=" << static_cast<int>(*d.identity.cid)
                      << " MID=" << static_cast<int>(*d.identity.mid)
                      << " mode=" << connection_mode_code(d.identity.connection_mode) << "\n";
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
            std::cout << "  LOD: " << lod_label_mm(*d.settings.lod_code) << "\n";
        }
        if (d.settings.debounce_ms) {
            std::cout << "  Debounce: " << *d.settings.debounce_ms << " ms\n";
        }
        if (d.settings.sleep_timer_sec) {
            std::cout << "  Sleep timer: " << *d.settings.sleep_timer_sec << " s\n";
        }
        if (!d.settings.dpi_stages.empty()) {
            std::cout << "  DPI stages (active ";
            if (d.settings.active_dpi_stage) {
                std::cout << "#" << (*d.settings.active_dpi_stage + 1);
            } else {
                std::cout << "unknown";
            }
            std::cout << "): ";
            for (size_t i = 0; i < d.settings.dpi_stages.size(); ++i) {
                if (i > 0) std::cout << ", ";
                const auto& stage = d.settings.dpi_stages[i];
                if (!stage.has_dpi()) {
                    std::cout << "unknown";
                } else {
                    std::cout << stage.x_dpi;
                    if (stage.y_dpi != stage.x_dpi) std::cout << " x " << stage.y_dpi;
                }
            }
            std::cout << "\n";
        }
        std::cout << "  Flash checksums: " << d.settings.valid_field_checksums
                  << " valid, " << d.settings.invalid_field_checksums << " invalid\n";
    }
}

} // namespace

int run_probe(int argc, char** argv, bool embedded) {
    bool json_only = false;
    std::string out_file;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--json") {
            json_only = true;
        } else if (arg == "--out") {
            if (!out_file.empty() || i + 1 >= argc || !argv[i + 1][0] || argv[i + 1][0] == '-') {
                std::cerr << "Expected one filename after --out\n";
                return 2;
            }
            out_file = argv[++i];
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "GearTune Read-Only Hardware Probe\nUsage: "
                      << (embedded ? "geartune --probe" : "geartune-probe")
                      << " [--json] [--out <file.json>]\n\n"
                      << "Reads identity, battery, and onboard settings without writing to flash.\n"
                      << "Incomplete reports can only be saved to a new file.\n";
            return 0;
        } else if (!(embedded && arg == "--probe")) {
            std::cerr << "Unknown argument: " << arg << "\n";
            return 2;
        }
    }

    DeviceManager manager;
    manager.register_driver(std::make_unique<compx::CompxDriver>(create_linux_hidraw_transport()));
    const auto snapshots = manager.probe_all_readonly();
    const auto json = snapshots_to_diagnostic_json(snapshots);
    const bool complete = has_complete_backup(snapshots);
    if (!out_file.empty()) {
        if (!save_report(out_file, json, complete)) {
            std::cerr << "Cannot save diagnostic JSON to " << out_file << "\n";
            return 1;
        }
        if (!complete) std::cerr << "Saved an incomplete diagnostic report to " << out_file << "\n";
    }

    if (json_only || (embedded && out_file.empty())) {
        std::cout << json;
    } else if (!embedded) {
        print_devices(snapshots);
        if (!out_file.empty() && complete) {
            std::cout << "\nSaved full diagnostic JSON to: " << out_file << "\n";
        } else if (out_file.empty()) {
            std::cout << "\nTip: pass --out zaopin-z2-max-probe.json to save a diagnostic report.\n";
        }
    }
    return std::cout.flush() ? 0 : 1;
}

} // namespace geartune
