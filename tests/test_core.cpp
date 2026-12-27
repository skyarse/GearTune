#include "core/device.hpp"
#include "core/hid_descriptor.hpp"
#include "core/hid_transport.hpp"
#include "core/json_export.hpp"
#include "drivers/compx/compx_driver.hpp"
#include "drivers/compx/compx_protocol.hpp"

#include <cassert>
#include <iostream>
#include <map>
#include <queue>
#include <vector>

using namespace geartune;
using namespace geartune::compx;

namespace {

std::vector<uint8_t> make_compx_vendor_descriptor() {
    // Usage Page (0xFF02), Usage (0x0002), Collection (Application), Report ID (0x08), End Collection
    return {
        0x06, 0x02, 0xFF, // Usage Page (Vendor 0xFF02)
        0x09, 0x02,       // Usage (0x02)
        0xA1, 0x01,       // Collection (Application)
        0x85, 0x08,       // Report ID (8)
        0xC0              // End Collection
    };
}

std::vector<uint8_t> make_standard_mouse_descriptor() {
    // Usage Page (Generic Desktop 0x01), Usage (Mouse 0x02), Collection (Application), End Collection
    return {
        0x05, 0x01, // Usage Page (Generic Desktop)
        0x09, 0x02, // Usage (Mouse)
        0xA1, 0x01, // Collection (Application)
        0xC0        // End Collection
    };
}

void write_pair(std::vector<uint8_t>& flash, size_t offset, uint8_t value) {
    const auto pair = encode_checked_pair(value);
    flash[offset] = pair[0];
    flash[offset + 1] = pair[1];
}

void write_quad(std::vector<uint8_t>& flash, size_t offset, uint8_t a, uint8_t b, uint8_t c) {
    flash[offset] = a;
    flash[offset + 1] = b;
    flash[offset + 2] = c;
    flash[offset + 3] = static_cast<uint8_t>(kChecksumTarget - static_cast<uint8_t>(a + b + c));
}

std::vector<uint8_t> make_sample_z2_max_flash() {
    std::vector<uint8_t> flash(kCoreFlashBytes, 0);
    write_pair(flash, 0x00, 0x40); // 8000 Hz
    write_pair(flash, 0x02, 4);    // 4 DPI stages
    write_pair(flash, 0x04, 1);    // active stage index 1 (second stage)
    write_pair(flash, 0x0A, 3);    // 0.7 mm LOD

    const int dpis[4] = {400, 800, 1600, 3200};
    const uint8_t colors[4][3] = {
        {255, 0, 0},
        {0, 255, 0},
        {0, 128, 255},
        {255, 255, 0},
    };
    for (int i = 0; i < 4; ++i) {
        const auto encoded = encode_paw3950_dpi(dpis[i], dpis[i]).value();
        for (int j = 0; j < 4; ++j) {
            flash[0x0C + i * 4 + j] = encoded[j];
        }
        write_quad(flash, 0x2C + i * 4, colors[i][0], colors[i][1], colors[i][2]);
    }

    // DPI LED
    write_pair(flash, 0x4C, 1);   // fixed
    write_pair(flash, 0x4E, 128); // brightness
    write_pair(flash, 0x50, 3);   // speed
    write_pair(flash, 0x52, 1);   // enabled

    // Default 6 buttons
    write_quad(flash, 0x60 + 0 * 4, 1, 0x01, 0); // Left
    write_quad(flash, 0x60 + 1 * 4, 1, 0x02, 0); // Right
    write_quad(flash, 0x60 + 2 * 4, 1, 0x04, 0); // Middle
    write_quad(flash, 0x60 + 3 * 4, 1, 0x08, 0); // Back
    write_quad(flash, 0x60 + 4 * 4, 1, 0x10, 0); // Forward
    write_quad(flash, 0x60 + 5 * 4, 2, 1, 0);    // DPI cycle

    write_pair(flash, 0xA9, 2);   // 2 ms debounce
    write_pair(flash, 0xAB, 1);   // Motion Sync on
    write_pair(flash, 0xAD, 6);   // 60 s LED-off delay
    write_pair(flash, 0xAF, 0);   // Angle snapping off
    write_pair(flash, 0xB1, 1);   // Ripple control on
    write_pair(flash, 0xB3, 1);   // LEDs off while moving
    write_pair(flash, 0xB5, 1);   // Peak timeout enabled
    write_pair(flash, 0xB7, 12);  // 120 s peak timeout
    write_pair(flash, 0xB9, 1);   // High performance mode
    write_pair(flash, 0xBB, 60);  // 60 s sleep timer
    return flash;
}

class FakeHidSession final : public HidSession {
public:
    explicit FakeHidSession(std::vector<uint8_t> flash) : flash_(std::move(flash)) {}

    bool write_report(const std::vector<uint8_t>& report, std::string& error) override {
        if (report.size() != kPacketSize) {
            error = "bad size";
            return false;
        }
        sent_commands.push_back(report[1]);

        Packet reply{};
        reply[0] = kReportId;
        reply[1] = report[1];
        reply[2] = 0;

        switch (report[1]) {
        case kCmdHandshake:
            reply[5] = 8;
            reply[10] = 7; // CID Zaopin
            reply[11] = 5; // MID Z2 Max
            reply[12] = 5; // 8K dongle
            break;
        case kCmdMouseOnline:
            reply[5] = 1;
            reply[6] = 1; // online
            break;
        case kCmdBattery:
            reply[5] = 4;
            reply[6] = 84;   // 84%
            reply[7] = 0;    // discharging
            reply[8] = 0x0F; // 4080 mV
            reply[9] = 0xF0;
            break;
        case kCmdFirmwareVersion:
            reply[5] = 2;
            reply[6] = 2;
            reply[7] = 17;
            break;
        case kCmdReceiverFirmware:
            reply[5] = 2;
            reply[6] = 1;
            reply[7] = 4;
            break;
        case kCmdGetProfile:
            reply[5] = 1;
            reply[6] = 0;
            break;
        case kCmdGetLongRange:
            reply[5] = 1;
            reply[6] = 1;
            break;
        case kCmdReadFlash: {
            const uint16_t addr = (static_cast<uint16_t>(report[3]) << 8) | report[4];
            const uint8_t len = report[5];
            reply[3] = report[3];
            reply[4] = report[4];
            reply[5] = len;
            for (uint8_t i = 0; i < len && (addr + i) < flash_.size(); ++i) {
                reply[6 + i] = flash_[addr + i];
            }
            break;
        }
        default:
            return true;
        }

        reply[16] = compute_packet_checksum(reply);
        inbox_.emplace(reply.begin(), reply.end());
        return true;
    }

    std::optional<std::vector<uint8_t>> read_report(int, std::string&) override {
        if (inbox_.empty()) {
            return std::nullopt;
        }
        auto pkt = inbox_.front();
        inbox_.pop();
        return pkt;
    }

    std::vector<uint8_t> sent_commands;

private:
    std::vector<uint8_t> flash_;
    std::queue<std::vector<uint8_t>> inbox_;
};

class FakeHidTransport final : public HidTransport {
public:
    std::vector<HidDeviceNode> nodes;
    std::vector<uint8_t> flash;
    mutable std::vector<uint8_t> recorded_commands;

    std::vector<HidDeviceNode> enumerate_by_vid(uint16_t vendor_id) const override {
        std::vector<HidDeviceNode> out;
        for (const auto& n : nodes) {
            if (n.vendor_id == vendor_id) {
                out.push_back(n);
            }
        }
        return out;
    }

    std::unique_ptr<HidSession> open(const std::string& path,
                                     bool& permission_denied,
                                     std::string& error) const override {
        for (const auto& n : nodes) {
            if (n.path == path) {
                if (n.permission_denied) {
                    permission_denied = true;
                    error = "permission denied";
                    return nullptr;
                }
                return std::make_unique<TrackingSession>(flash, recorded_commands);
            }
        }
        error = "not found";
        return nullptr;
    }

private:
    class TrackingSession final : public HidSession {
    public:
        TrackingSession(std::vector<uint8_t> f, std::vector<uint8_t>& sink)
            : inner_(std::move(f)), sink_(sink) {}

        bool write_report(const std::vector<uint8_t>& report, std::string& error) override {
            if (report.size() >= 2) {
                sink_.push_back(report[1]);
            }
            return inner_.write_report(report, error);
        }

        std::optional<std::vector<uint8_t>> read_report(int timeout_ms, std::string& error) override {
            return inner_.read_report(timeout_ms, error);
        }

    private:
        FakeHidSession inner_;
        std::vector<uint8_t>& sink_;
    };
};

void test_hid_descriptor_parser() {
    const auto vendor_desc = make_compx_vendor_descriptor();
    const auto mouse_desc = make_standard_mouse_descriptor();

    assert(has_hid_collection(vendor_desc, kUsagePage, kUsage, kReportId));
    assert(!has_hid_collection(vendor_desc, kUsagePage, kUsage, 0x09));
    assert(!has_hid_collection(mouse_desc, kUsagePage, kUsage, kReportId));
    assert(has_hid_collection(mouse_desc, 0x01, 0x02));
}

void test_safety_guards_and_checksums() {
    // Dangerous radio/DFU/identity commands must NEVER be built even with allow_writes=true.
    const uint8_t forbidden[] = {
        kCmdForbiddenPairing,
        kCmdForbiddenPairingStatus,
        kCmdForbiddenFactoryReset,
        kCmdForbiddenSetVidPid,
        kCmdForbiddenSetUsbString,
        kCmdForbiddenEnterDfu,
        kCmdForbiddenEnterMtkTest,
    };
    for (uint8_t cmd : forbidden) {
        assert(is_command_forbidden(cmd));
        assert(!build_request_packet(cmd, 0, {}, false).has_value());
        assert(!build_request_packet(cmd, 0, {}, true).has_value());
    }

    // Write flash must be blocked in read-only mode, and blocked for out-of-range addresses.
    assert(!build_write_flash_packet(0x0000, {0x01, 0x54}, false).has_value());
    assert(!build_write_flash_packet(0x1F00, {0x01, 0x54}, true).has_value());

    const auto ok_write = build_write_flash_packet(0x0000, {0x01, 0x54}, true);
    assert(ok_write.has_value());
    std::vector<uint8_t> echo(ok_write->begin(), ok_write->end());
    assert(verify_write_echo(*ok_write, echo));
    echo[6] ^= 1;
    assert(!verify_write_echo(*ok_write, echo));

    // Verify battery query matches documented packet: 08 04 00 ... 00 49
    const auto bat_pkt = build_request_packet(kCmdBattery, 0, {}, false);
    assert(bat_pkt.has_value());
    assert((*bat_pkt)[0] == 0x08);
    assert((*bat_pkt)[1] == 0x04);
    assert((*bat_pkt)[16] == 0x49);
}

void test_paw3950_dpi_and_polling() {
    for (int dpi : {50, 400, 800, 1600, 3200, 12800, 26000, 30000}) {
        const auto enc = encode_paw3950_dpi(dpi, dpi);
        assert(enc.has_value());
        const auto dec = decode_paw3950_dpi(enc->data());
        assert(dec.checksum_ok);
        assert(dec.x_dpi == dpi);
        assert(dec.y_dpi == dpi);
    }

    assert(!encode_paw3950_dpi(25, 25).has_value());
    assert(!encode_paw3950_dpi(35000, 35000).has_value());

    for (int hz : {125, 250, 500, 1000, 2000, 4000, 8000}) {
        const auto code = encode_polling_rate_code(hz);
        assert(code.has_value());
        assert(decode_polling_rate_hz(*code) == hz);
    }
}

void test_full_mock_readonly_probe_and_json() {
    auto transport = std::make_shared<FakeHidTransport>();
    transport->flash = make_sample_z2_max_flash();

    // Add both the standard mouse node (must be ignored) and the vendor config node (must be probed).
    HidDeviceNode std_mouse;
    std_mouse.path = "/dev/hidraw0";
    std_mouse.vendor_id = kVendorId;
    std_mouse.product_id = 0xF517;
    std_mouse.accessible = true;
    std_mouse.report_descriptor = make_standard_mouse_descriptor();

    HidDeviceNode vendor_node;
    vendor_node.path = "/dev/hidraw1";
    vendor_node.vendor_id = kVendorId;
    vendor_node.product_id = 0xF517;
    vendor_node.accessible = true;
    vendor_node.report_descriptor = make_compx_vendor_descriptor();

    transport->nodes = {std_mouse, vendor_node};

    DriverOptions opts;
    opts.inter_packet_delay_ms = 0;
    opts.reply_timeout_ms = 50;
    opts.max_retries = 1;

    CompxDriver driver(transport, opts);
    const auto snaps = driver.probe_all_readonly();
    assert(snaps.size() == 1);

    const auto& d = snaps[0];
    assert(d.link_state == LinkState::Online);
    assert(d.read_only_enforced);
    assert(d.identity.model_name == "ZAOPIN Z2 Max");
    assert(d.identity.sensor_name == "PAW3950");
    assert(d.identity.exact_model_verified);
    assert(d.identity.connection_mode == ConnectionMode::Wireless8K);
    assert(d.identity.mouse_firmware == "2.17");
    assert(d.identity.receiver_firmware == "1.04");
    assert(d.battery.percent == 84);
    assert(d.battery.charging == false);
    assert(d.battery.voltage_mv == 4080);

    assert(d.settings.polling_rate_hz == 8000);
    assert(d.settings.dpi_stage_count == 4);
    assert(d.settings.active_dpi_stage == 1);
    assert(d.settings.dpi_stages.size() == 4);
    assert(d.settings.dpi_stages[0].x_dpi == 400);
    assert(d.settings.dpi_stages[1].x_dpi == 800);
    assert(d.settings.dpi_stages[2].x_dpi == 1600);
    assert(d.settings.dpi_stages[3].x_dpi == 3200);
    assert(d.settings.lod_code == 3);
    assert(d.settings.debounce_ms == 2);
    assert(d.settings.motion_sync == true);
    assert(d.settings.angle_snapping == false);
    assert(d.settings.ripple_control == true);
    assert(d.settings.sleep_timer_sec == 60);
    assert(d.settings.peak_timeout_sec == 120);
    assert(d.settings.sensor_mode_code == 1);
    assert(d.settings.long_range_mode == true);
    assert(d.settings.invalid_field_checksums == 0);
    assert(d.settings.buttons.size() == 6);
    assert(d.settings.buttons[5].action_code == "dpi_cycle");

    // Verify ZERO write or forbidden commands were ever transmitted during probe.
    for (uint8_t cmd : transport->recorded_commands) {
        assert(!is_command_forbidden(cmd));
        assert(is_command_readonly(cmd));
        assert(cmd != kCmdWriteFlash);
    }

    const std::string json = snapshots_to_diagnostic_json(snaps);
    assert(json.find("\"ZAOPIN Z2 Max\"") != std::string::npos);
    assert(json.find("\"polling_rate_hz\": 8000") != std::string::npos);
    assert(json.find("\"sleep_timer_sec\": 60") != std::string::npos);
}

void test_permission_denied_reporting() {
    auto transport = std::make_shared<FakeHidTransport>();
    HidDeviceNode denied_node;
    denied_node.path = "/dev/hidraw3";
    denied_node.vendor_id = kVendorId;
    denied_node.product_id = 0xF517;
    denied_node.permission_denied = true;
    transport->nodes = {denied_node};

    DriverOptions opts;
    opts.inter_packet_delay_ms = 0;
    CompxDriver driver(transport, opts);
    const auto snaps = driver.probe_all_readonly();
    assert(snaps.size() == 1);
    assert(snaps[0].link_state == LinkState::PermissionDenied);
    assert(snaps[0].identity.model_name == "ZAOPIN Z2 Max");
}

} // namespace

int main() {
    test_hid_descriptor_parser();
    test_safety_guards_and_checksums();
    test_paw3950_dpi_and_polling();
    test_full_mock_readonly_probe_and_json();
    test_permission_denied_reporting();
    std::cout << "All GearTune C++20 core & protocol tests passed!\n";
    return 0;
}
