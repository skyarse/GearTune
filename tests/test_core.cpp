#include "core/device.hpp"
#include "core/hid_descriptor.hpp"
#include "core/hid_transport.hpp"
#include "core/json_export.hpp"
#include "drivers/compx/compx_driver.hpp"
#include "drivers/compx/compx_protocol.hpp"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <iostream>
#include <deque>
#include <functional>
#include <thread>
#include <vector>

#ifdef NDEBUG
#error "GearTune tests require active assertions"
#endif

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
        0x75, 0x08,       // Report Size (8)
        0x95, 0x10,       // Report Count (16)
        0x81, 0x02,       // Input (Data, Variable)
        0x91, 0x02,       // Output (Data, Variable)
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

class FakeHidTransport final : public HidTransport {
public:
    std::vector<HidDeviceNode> nodes;
    mutable std::vector<uint8_t> flash;
    mutable std::vector<uint16_t> flash_writes;
    mutable std::vector<uint8_t> recorded_commands;
    mutable std::vector<uint8_t> driver_status;
    mutable int opens = 0;
    mutable int reads = 0;
    uint8_t cid = 7;
    uint8_t mid = 5;
    uint8_t profile = 0;
    uint8_t fail_write_on = 0;
    uint8_t fail_read_on = 0;
    std::function<void(std::deque<Packet>&)> filter;

    std::vector<HidDeviceNode> enumerate_by_vid(uint16_t vendor_id) const override {
        std::vector<HidDeviceNode> out;
        for (const auto& n : nodes) {
            if (n.vendor_id == vendor_id) {
                out.push_back(n);
            }
        }
        return out;
    }

    std::unique_ptr<HidSession> open(const HidDeviceNode& node,
                                     bool& permission_denied,
                                     std::string& error) const override;
};

class FakeHidSession final : public HidSession {
public:
    explicit FakeHidSession(const FakeHidTransport& device) : device_(device) {}

    bool write_report(const std::vector<uint8_t>& report, std::string& error) override {
        if (report.size() != kPacketSize) {
            error = "bad size";
            return false;
        }
        device_.recorded_commands.push_back(report[1]);
        if (report[1] == device_.fail_write_on) {
            error = "write failed";
            return false;
        }

        Packet reply{};
        reply[0] = kReportId;
        reply[1] = report[1];
        reply[2] = 0;

        switch (report[1]) {
        case kCmdHandshake:
            reply[5] = 8;
            reply[10] = device_.cid;
            reply[11] = device_.mid;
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
            reply[7] = 0x17;
            break;
        case kCmdReceiverFirmware:
            reply[5] = 2;
            reply[6] = 1;
            reply[7] = 4;
            break;
        case kCmdGetProfile:
            reply[5] = 1;
            reply[6] = device_.profile;
            break;
        case kCmdGetLongRange:
            reply[5] = 1;
            reply[6] = 1;
            break;
        case kCmdPcDriverStatus:
            device_.driver_status.push_back(report[6]);
            reply[5] = 1;
            reply[6] = report[6];
            break;
        case kCmdWriteFlash: {
            std::copy(report.begin(), report.end(), reply.begin());
            const uint16_t addr = (report[3] << 8) | report[4];
            const uint8_t len = report[5];
            assert(report[0] == kReportId && report[2] == 0 && report[16] == compute_packet_checksum(reply));
            assert(((addr == 0x02 || addr == 0x04) && len == 2) ||
                   (addr >= 0x0C && addr <= 0x20 && addr % 4 == 0 && len == 4));
            assert(verify_group_checksum(report.data() + 6, len));
            device_.flash_writes.push_back(addr);
            std::copy_n(report.begin() + 6, len, device_.flash.begin() + addr);
            // Even an interrupted change must leave a selectable stage.
            assert(device_.flash[0x04] < device_.flash[0x02]);
            break;
        }
        case kCmdReadFlash: {
            const uint16_t addr = (static_cast<uint16_t>(report[3]) << 8) | report[4];
            const uint8_t len = report[5];
            reply[3] = report[3];
            reply[4] = report[4];
            reply[5] = len;
            for (uint8_t i = 0; i < len && (addr + i) < device_.flash.size(); ++i) {
                reply[6 + i] = device_.flash[addr + i];
            }
            break;
        }
        default:
            return true;
        }

        inbox_.push_back(reply);
        if (device_.filter) {
            device_.filter(inbox_);
        }
        return true;
    }

    std::optional<std::vector<uint8_t>> read_report(int timeout_ms, std::string& error) override {
        ++device_.reads;
        if (device_.recorded_commands.back() == device_.fail_read_on) {
            error = "read failed";
            return std::nullopt;
        }
        if (inbox_.empty()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(timeout_ms));
            return std::nullopt;
        }
        auto pkt = inbox_.front();
        inbox_.pop_front();
        pkt[16] = compute_packet_checksum(pkt);
        return std::vector<uint8_t>(pkt.begin(), pkt.end());
    }

private:
    const FakeHidTransport& device_;
    std::deque<Packet> inbox_;
};

std::unique_ptr<HidSession> FakeHidTransport::open(const HidDeviceNode& node,
                                                   bool& permission_denied,
                                                   std::string& error) const {
    if (node.permission_denied) {
        permission_denied = true;
        error = "permission denied";
        return nullptr;
    }
    ++opens;
    return std::make_unique<FakeHidSession>(*this);
}

std::shared_ptr<FakeHidTransport> make_mouse() {
    auto transport = std::make_shared<FakeHidTransport>();
    transport->flash = make_sample_z2_max_flash();
    HidDeviceNode vendor_node;
    vendor_node.path = "/dev/hidraw1";
    vendor_node.vendor_id = kVendorId;
    vendor_node.product_id = 0xF517;
    vendor_node.accessible = true;
    vendor_node.report_descriptor = make_compx_vendor_descriptor();
    transport->nodes.push_back(vendor_node);
    return transport;
}

DeviceSnapshot probe(const std::shared_ptr<FakeHidTransport>& mouse, DriverOptions options = {0, 10, 1}) {
    return CompxDriver(mouse, options).probe_all_readonly().at(0);
}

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
        kCmdWriteFlash,
        kCmdSetProfile,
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

    // The opt-in flag must not enable an unscoped write, even to a valid DPI field.
    assert(!build_write_flash_packet(0x0000, {0x01, 0x54}, false).has_value());
    assert(!build_write_flash_packet(0x1F00, {0x01, 0x54}, true).has_value());
    assert(!build_request_packet(kCmdWriteFlash, 0, {1, 0x54}, false));
    assert(!build_request_packet(kCmdWriteFlash, 0x1F00, {1, 0x54}, true));
    assert(!build_request_packet(kCmdWriteFlash, 0, {}, true));
    assert(!build_write_flash_packet(0, {}, true));
    assert(!build_request_packet(kCmdWriteFlash, 0xBF, {1, 0x54}, true));
    assert(!build_write_flash_packet(0xBF, {1, 0x54}, true));

    const auto dpi = encode_paw3950_dpi(650, 650).value();
    assert(!build_write_flash_packet(0x10, {dpi.begin(), dpi.end()}, true));
    assert(!build_request_packet(kCmdWriteFlash, 0x10, {dpi.begin(), dpi.end()}, true));
    assert(!build_write_flash_packet(0x02, {2, 0x53}, true));
    assert(!build_write_flash_packet(0x04, {1, 0x54}, true));

    const auto status = build_request_packet(kCmdPcDriverStatus, 0, {1}).value();
    std::vector<uint8_t> echo(status.begin(), status.end());
    assert(verify_write_echo(status, echo));
    echo[6] ^= 1;
    assert(!verify_write_echo(status, echo));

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

void test_full_mock_readonly_probe_and_json(uint8_t mid) {
    auto transport = make_mouse();
    transport->mid = mid;

    // Add both the standard mouse node (must be ignored) and the vendor config node (must be probed).
    HidDeviceNode std_mouse;
    std_mouse.path = "/dev/hidraw0";
    std_mouse.vendor_id = kVendorId;
    std_mouse.product_id = 0xF517;
    std_mouse.accessible = true;
    std_mouse.report_descriptor = make_standard_mouse_descriptor();

    transport->nodes.insert(transport->nodes.begin(), std_mouse);
    auto invalid_node = std_mouse;
    invalid_node.path = "/dev/hidraw2";
    invalid_node.report_descriptor = {0x06, 0x02, 0xFF, 0x09, 0x02, 0xA1, 0x01,
                                      0x75, 0x08, 0x95, 0x10, 0x81, 0x02, 0xC0};
    transport->nodes.push_back(invalid_node);

    DriverOptions opts;
    opts.inter_packet_delay_ms = 0;
    opts.reply_timeout_ms = 50;
    opts.max_retries = 1;

    CompxDriver driver(transport, opts);
    const auto snaps = driver.probe_all_readonly();
    assert(snaps.size() == 1);
    assert(std::count(transport->recorded_commands.begin(), transport->recorded_commands.end(),
                      kCmdHandshake) == 1);

    const auto& d = snaps[0];
    assert(d.link_state == LinkState::Online);
    assert(d.complete() && d.warnings.empty());
    assert(d.read_only_enforced);
    assert(d.identity.cid == 7 && d.identity.mid == mid);
    assert(d.identity.device_type_code == 5);
    assert(d.identity.model_name == "ZAOPIN Z2 Max");
    assert(d.identity.sensor_name == "PAW3950");
    assert(d.identity.exact_model_verified);
    assert(d.identity.connection_mode == ConnectionMode::Wireless8K);
    assert(d.identity.mouse_firmware == "2.17");
    assert(d.identity.receiver_firmware == "1.04");
    assert(d.battery.percent == 84);
    assert(d.battery.charging == false);
    assert(d.battery.voltage_mv == 4080);

    assert(d.settings.active_profile == 0 && d.settings.profile_verified);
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
    assert(d.settings.raw_config_flash == transport->flash);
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
    assert(json.find("\"mid\": " + std::to_string(mid) + ",") != std::string::npos);
    assert(json.find("\"backup_complete\": true") != std::string::npos);
    assert(json.find("\"exact_model_verified\": true") != std::string::npos);
    assert(json.find("\"exact_model_unconfirmed\"") == std::string::npos);
    assert(json.find("\"model_name\": \"ZAOPIN Z2 Max\"") != std::string::npos);
    assert(json.find("\"polling_rate_hz\": 8000") != std::string::npos);
    assert(json.find("\"sleep_timer_sec\": 60") != std::string::npos);
}

void test_dpi_writes_blocked(uint8_t mid) {
    auto mouse = make_mouse();
    mouse->mid = mid;
    // Include two hidden levels with valid values and LED colors.
    write_quad(mouse->flash, 0x1C, 7, 7, 0x12);
    write_quad(mouse->flash, 0x20, 127, 127, 0);
    write_quad(mouse->flash, 0x3C, 255, 128, 0);
    write_quad(mouse->flash, 0x40, 0, 255, 255);
    const auto first = mouse->flash;
    const auto snapshot = probe(mouse);
    const auto original = validated_dpi(snapshot).value();
    assert(original.stages[1].x == 800);
    DpiConfig full{5, valid_dpi_slots(snapshot)};
    assert(full.stages.size() == 6);
    assert((full.stages[4] == DpiValue{800, 800}));

    auto change = original;
    change.stages[1] = {650, 650};
    auto shrink = original;
    shrink.stages.resize(2);
    auto select = original;
    select.active = 2;

    // The receiver may switch profiles at any point, including after the last check.
    auto second = first;
    write_quad(second, 0x10, 31, 31, 0); // 1600 DPI
    const auto other = second;
    mouse->filter = [&](auto& inbox) {
        const auto& packet = inbox.back();
        if (packet[1] == kCmdReadFlash && packet[4] == 2 && packet[5] == 4) {
            mouse->flash.swap(second);
            mouse->profile ^= 1;
        }
    };
    CompxDriver driver(mouse, {0, 10, 1});
    const auto opens = mouse->opens;
    mouse->recorded_commands.clear();
    for (const auto& edit : {change, shrink, select, full}) {
        assert(driver.apply_dpi(snapshot, edit) == DpiWriteResult::Unsupported);
        assert(mouse->flash == first && second == other);
    }
    mouse->profile = 1;
    mouse->flash.swap(second);
    assert(driver.apply_dpi(snapshot, change) == DpiWriteResult::Unsupported);
    assert(mouse->opens == opens && mouse->recorded_commands.empty() && mouse->flash_writes.empty());
    assert(mouse->flash == other && second == first);
    assert(decode_paw3950_dpi(mouse->flash.data() + 0x10).x_dpi == 1600);
}

void test_dpi_rejections() {
    auto mouse = make_mouse();
    mouse->mid = 14;
    write_quad(mouse->flash, 0x1C, 95, 95, 0); // Missing LED color.
    const auto initial = probe(mouse);
    CompxDriver driver(mouse, {0, 10, 1});
    assert(valid_dpi_slots(initial).size() == 4);
    const auto reject = [&](const DpiConfig& config) {
        assert(driver.apply_dpi(initial, config) == DpiWriteResult::Invalid);
    };
    reject({0, {}});
    reject({0, std::vector<DpiValue>(7, {800, 800})});
    reject({-1, {{800, 800}}});
    reject({1, {{800, 800}}});
    for (auto bad : {DpiValue{0, 800}, DpiValue{800, 825}, DpiValue{30050, 800}}) {
        reject({0, {{1600, 1600}, bad}});
    }
    auto expanded = validated_dpi(initial).value();
    expanded.stages.push_back({4800, 4800});
    reject(expanded);
    assert(mouse->flash_writes.empty());

    const auto stale = [](auto change) {
        auto device = make_mouse();
        const auto snapshot = probe(device);
        change(*device);
        CompxDriver writer(device, {0, 10, 1});
        assert(writer.apply_dpi(snapshot, {0, {{800, 800}}}) == DpiWriteResult::Unsupported);
        assert(device->flash_writes.empty());
    };
    stale([](auto& d) { d.mid = 14; });
    stale([](auto& d) { ++d.profile; });
    stale([](auto& d) { write_pair(d.flash, 0xA9, 8); });
    stale([](auto& d) { d.nodes[0].report_descriptor = make_standard_mouse_descriptor(); });
    stale([](auto& d) {
        d.nodes.push_back(d.nodes.front());
        d.nodes.back().path = "/dev/hidraw2";
    });

    auto unsafe = initial;
    unsafe.identity.exact_model_verified = false;
    unsafe.warnings = {"exact_model_unconfirmed"};
    assert(!validated_dpi(unsafe));
    unsafe = initial;
    unsafe.settings.raw_config_flash[0x0C] ^= 1;
    assert(!validated_dpi(unsafe));
    unsafe = initial;
    unsafe.settings.active_profile.reset();
    assert(!validated_dpi(unsafe));
    unsafe = initial;
    unsafe.warnings.push_back("driver_deactivation_unconfirmed");
    assert(!validated_dpi(unsafe));
    mouse->nodes[0].product_id = 0xF526;
    assert(!validated_dpi(probe(mouse)));
    mouse->nodes[0].product_id = 0xF517;
    mouse->mid = 4;
    assert(!validated_dpi(probe(mouse)));
}

void test_profile_consistency(uint8_t mid) {
    enum Scenario { switched, transient, second_pass, missing, invalid, lost, partial, radio_change };
    for (const auto scenario : {switched, transient, second_pass, missing, invalid, lost, partial, radio_change}) {
        auto mouse = make_mouse();
        mouse->mid = mid;
        auto other = mouse->flash;
        write_quad(other, 0x10, 31, 31, 0); // 1600 DPI
        write_pair(other, 0xA9, 8);
        size_t chunks = 0;
        mouse->filter = [&](auto& inbox) {
            auto& packet = inbox.back();
            if (packet[1] == kCmdGetProfile) {
                if (scenario == missing) {
                    inbox.clear();
                    return;
                }
                if (scenario == invalid) packet[6] = 4;
                if (scenario == lost && chunks == 1) inbox.clear();
                if (scenario == transient && chunks == 1) {
                    // Switch for one chunk and back before the next profile query.
                    mouse->flash.swap(other);
                    mouse->profile = 1;
                }
                return;
            }
            if (packet[1] == kCmdGetLongRange && scenario == radio_change && chunks > 0) packet[6] = 0;
            if (packet[1] != kCmdReadFlash) return;
            ++chunks;
            const bool verifying = chunks > (kCoreFlashBytes + 9) / 10;
            if (scenario == partial && verifying && packet[4] == 0x50) {
                inbox.clear();
                return;
            }
            if ((scenario == switched && packet[4] == 0x50) ||
                (scenario == second_pass && verifying && packet[4] == 0) ||
                (scenario == transient && mouse->profile == 1)) {
                mouse->flash.swap(other);
                mouse->profile ^= 1;
            }
        };
        const auto result = probe(mouse);
        assert(!result.complete() && result.identity.exact_model_verified);
        assert(result.link_state == LinkState::Online && result.battery.percent == 84);
        assert(!result.settings.profile_verified && !result.settings.active_profile);
        assert(!result.settings.long_range_mode && result.settings.raw_config_flash.empty());
        assert(result.settings.dpi_stages.empty() && !result.settings.debounce_ms);
        assert(!validated_dpi(result) && mouse->flash_writes.empty() && mouse->driver_status.empty());
        assert(result.status_detail == (scenario == missing || scenario == invalid
                                            ? "profile_unavailable" : "profile_unstable"));
        const auto json = snapshots_to_diagnostic_json({result});
        assert(json.find("\"backup_complete\": false") != std::string::npos);
        assert(json.find("\"raw_config_flash_hex\": \"\"") != std::string::npos);

        mouse->filter = {};
        const auto retry = probe(mouse);
        assert(retry.complete() && retry.settings.active_profile == mouse->profile);
        assert(retry.settings.raw_config_flash == mouse->flash);
    }
}

void test_flash_reply_matching() {
    auto mouse = make_mouse();
    Packet first{};
    mouse->filter = [&](auto& inbox) {
        const auto packet = inbox.back();
        if (packet[1] != kCmdReadFlash) return;
        if (packet[4] == 0) first = packet;
        if (packet[4] == 0x50) inbox.push_front(first);
        if (packet[4] == 0xBE) {
            first[4] = 0xBE; // Right address, wrong length.
            inbox.push_front(first);
        }
    };
    const auto valid = probe(mouse);
    assert(valid.complete());
    assert(valid.settings.led.dpi_led_speed == 3);
    assert(valid.settings.raw_config_flash == mouse->flash);

    mouse->filter = [](auto& inbox) {
        auto& packet = inbox.back();
        if (packet[1] == kCmdReadFlash && packet[4] == 0x50) packet[4] = 0;
    };
    const auto partial = probe(mouse);
    assert(!partial.complete());
    assert(partial.settings.raw_config_flash.size() == 0x50);
    assert(partial.status_detail == "flash_read_unavailable");
    assert(mouse->driver_status.empty());
}

void test_identity_and_connection() {
    auto check_unknown = [](uint8_t cid, uint8_t mid) {
        auto mouse = make_mouse();
        mouse->cid = cid;
        mouse->mid = mid;
        const auto unknown = probe(mouse);
        assert(unknown.link_state == LinkState::ProtocolMismatch);
        assert(!unknown.identity.exact_model_verified);
        assert(mouse->recorded_commands == std::vector<uint8_t>{kCmdHandshake});
    };
    check_unknown(2, 76);
    check_unknown(2, 14);
    check_unknown(7, 76);
    check_unknown(7, 15);
    check_unknown(7, 16);

    auto mouse = make_mouse();
    mouse->filter = [](auto& inbox) {
        if (inbox.back()[1] == kCmdMouseOnline) inbox.back()[6] = 0;
    };
    assert(probe(mouse).link_state == LinkState::Sleeping);
    assert(mouse->recorded_commands.size() == 2);

    mouse = make_mouse();
    mouse->nodes[0].product_id = 0xF526;
    mouse->fail_write_on = kCmdMouseOnline;
    mouse->filter = [](auto& inbox) {
        if (inbox.back()[1] == kCmdHandshake) inbox.back()[12] = 3;
    };
    const auto wired = probe(mouse);
    assert(wired.complete());
    assert(wired.identity.connection_mode == ConnectionMode::Wired8K);
    assert(wired.identity.receiver_firmware.empty());
}

void test_mid14_receiver_scope() {
    auto check_unconfirmed = [](uint16_t pid, uint8_t type) {
        auto mouse = make_mouse();
        mouse->nodes[0].product_id = pid;
        mouse->mid = 14;
        mouse->filter = [type](auto& inbox) {
            if (inbox.back()[1] == kCmdHandshake) inbox.back()[12] = type;
        };
        const auto snapshot = probe(mouse);
        assert(snapshot.link_state == LinkState::Online);
        assert(snapshot.identity.model_name == "ZAOPIN (MID 14)");
        assert(!snapshot.identity.exact_model_verified && !snapshot.complete());
        assert(snapshot.warnings == std::vector<std::string>{"exact_model_unconfirmed"});
        assert(!validated_dpi(snapshot));
        const auto json = snapshots_to_diagnostic_json({snapshot});
        assert(json.find("\"backup_complete\": false") != std::string::npos);
        assert(json.find("\"exact_model_verified\": false") != std::string::npos);
        assert(json.find("\"exact_model_unconfirmed\"") != std::string::npos);
    };
    check_unconfirmed(0xF524, 5);
    check_unconfirmed(0xF517, 1);
    check_unconfirmed(0xF526, 3);

    auto mouse = make_mouse();
    mouse->mid = 14;
    mouse->flash[0x0C] ^= 1;
    const auto corrupt = probe(mouse);
    assert(corrupt.identity.exact_model_verified && !corrupt.complete());
    assert(!validated_dpi(corrupt));
    assert(corrupt.warnings == std::vector<std::string>{"some_flash_field_checksums_failed_verify_before_writes"});
}

void test_no_profile_support() {
    auto mouse = make_mouse();
    mouse->filter = [](auto& inbox) {
        if (inbox.back()[1] == kCmdGetProfile) inbox.back()[5] = 0;
    };
    const auto result = probe(mouse);
    assert(result.status_detail == "profiles_unsupported" && !result.complete());
    assert(!result.settings.active_profile && !result.settings.profile_verified);
    assert(result.settings.raw_config_flash == mouse->flash);
    assert(result.settings.dpi_stages.at(1).x_dpi == 800);
}

void test_unavailable_fields() {
    auto mouse = make_mouse();
    mouse->flash.assign(kCoreFlashBytes, 0);
    const auto empty = probe(mouse);
    assert(!empty.complete());
    assert(empty.settings.raw_config_flash == mouse->flash);
    assert(empty.settings.dpi_stages.empty());
    assert(!empty.settings.active_dpi_stage);
    assert(empty.settings.buttons[0].action_code.empty());

    mouse->flash = make_sample_z2_max_flash();
    write_pair(mouse->flash, 0x04, 7);
    const auto bad_index = probe(mouse);
    assert(!bad_index.settings.active_dpi_stage);
    assert(bad_index.settings.invalid_field_checksums == 0);
    assert(bad_index.warnings == std::vector<std::string>{"invalid_active_dpi_stage"});

    mouse->flash = make_sample_z2_max_flash();
    mouse->flash[0x0C] ^= 1;
    const auto corrupt = probe(mouse);
    assert(!corrupt.settings.dpi_stages[0].has_dpi());
    assert(corrupt.settings.dpi_stages[0].color_checksum_ok);
    assert(corrupt.settings.dpi_stages[1].has_dpi());
    assert(corrupt.settings.invalid_field_checksums == 1);

    mouse->filter = [](auto& inbox) {
        if (inbox.back()[1] == kCmdHandshake) inbox.back()[11] = 9;
    };
    write_quad(mouse->flash, 0x0C, 18, 18, 0);
    write_quad(mouse->flash, 0x10, 9, 9, 0);
    const auto z11 = probe(mouse);
    assert(z11.settings.invalid_field_checksums == 0);
    assert(!z11.settings.dpi_stages[0].has_dpi());
    assert(!z11.settings.dpi_stages[1].has_dpi());
    assert(z11.warnings == std::vector<std::string>{"paw3311_dpi_unavailable"});
}

void test_transport_errors_and_cancellation() {
    auto mouse = make_mouse();
    mouse->fail_read_on = kCmdHandshake;
    const auto disconnected = probe(mouse, {0, 100, 3});
    assert(disconnected.link_state == LinkState::Error);
    assert(disconnected.status_detail == "read failed");
    assert(mouse->reads == 1 && mouse->recorded_commands.size() == 1);

    mouse = make_mouse();
    mouse->fail_write_on = kCmdBattery;
    const auto lost = probe(mouse, {0, 100, 3});
    assert(lost.link_state == LinkState::Error);
    assert(lost.status_detail == "write failed");
    assert(mouse->recorded_commands.size() == 3);

    mouse = make_mouse();
    std::stop_source stop;
    mouse->filter = [&](auto& inbox) {
        if (inbox.back()[1] == kCmdBattery) stop.request_stop();
    };
    const auto cancelled = probe(mouse, {0, 100, 3, stop.get_token()});
    assert(cancelled.status_detail == "probe_cancelled");
    assert(mouse->reads == 2 && mouse->recorded_commands.size() == 3);

    mouse = make_mouse();
    std::stop_source during_flash;
    mouse->filter = [&](auto& inbox) {
        if (inbox.back()[1] == kCmdReadFlash && inbox.back()[4] == 0x50) during_flash.request_stop();
    };
    const auto interrupted = probe(mouse, {0, 10, 1, during_flash.get_token()});
    assert(interrupted.status_detail == "probe_cancelled" && !interrupted.complete());
    assert(interrupted.settings.raw_config_flash.empty() && mouse->driver_status.empty());
}

void test_temporary_driver_status() {
    auto mid14 = make_mouse();
    mid14->mid = 14;
    mid14->filter = [](auto& inbox) {
        if (inbox.back()[1] == kCmdReadFlash) inbox.clear();
    };
    const auto partial = probe(mid14);
    assert(partial.identity.exact_model_verified);
    assert(partial.status_detail == "flash_read_unavailable");
    assert(partial.battery.percent == 84 && !partial.complete());
    assert(mid14->driver_status.empty());

    enum Scenario { success, lost_on, lost_off, no_flash, cancel, profile_change };
    for (const auto scenario : {success, lost_on, lost_off, no_flash, cancel, profile_change}) {
        auto mouse = make_mouse();
        std::stop_source stop;
        mouse->filter = [&](auto& inbox) {
            const auto packet = inbox.back();
            if (packet[1] == kCmdReadFlash) {
                if (mouse->driver_status.empty() || scenario == no_flash) {
                    inbox.clear();
                } else if (scenario == profile_change && packet[4] == 0x50) {
                    ++mouse->profile;
                } else if (scenario == cancel) {
                    stop.request_stop();
                }
            }
            if (packet[1] == kCmdPcDriverStatus) {
                if (scenario == lost_off && packet[6] == 0) inbox.clear();
                if (scenario == lost_on && packet[6] == 1) inbox.back()[6] = 0;
            }
        };
        const auto result = probe(mouse, {0, 10, 1, stop.get_token()});
        assert((mouse->driver_status == std::vector<uint8_t>{1, 0}));
        assert(result.complete() == (scenario == success));
        if (scenario == lost_off) {
            assert(result.settings.raw_config_flash == mouse->flash);
            assert(result.warnings == std::vector<std::string>{"driver_deactivation_unconfirmed"});
        }
        if (scenario == lost_on) {
            assert(result.settings.raw_config_flash.empty());
            assert(result.warnings.at(0) == "driver_activation_unconfirmed");
        }
        if (scenario == profile_change) {
            assert(result.status_detail == "profile_unstable" && result.settings.raw_config_flash.empty());
        }
        if (scenario == cancel) assert(result.status_detail == "probe_cancelled");
    }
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
    assert(!snaps[0].identity.exact_model_verified);
    assert(snaps[0].identity.model_name == "CompX / ZAOPIN Mouse");
}

} // namespace

int main() {
    test_hid_descriptor_parser();
    test_safety_guards_and_checksums();
    test_paw3950_dpi_and_polling();
    test_full_mock_readonly_probe_and_json(5);
    test_full_mock_readonly_probe_and_json(14);
    for (uint8_t mid : {5, 14}) {
        test_dpi_writes_blocked(mid);
        test_profile_consistency(mid);
    }
    test_dpi_rejections();
    test_flash_reply_matching();
    test_identity_and_connection();
    test_mid14_receiver_scope();
    test_no_profile_support();
    test_unavailable_fields();
    test_transport_errors_and_cancellation();
    test_temporary_driver_status();
    test_permission_denied_reporting();
    std::cout << "All GearTune C++20 core & protocol tests passed!\n";
    return 0;
}
