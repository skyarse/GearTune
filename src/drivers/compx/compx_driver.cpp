#include "drivers/compx/compx_driver.hpp"

#include "core/hid_descriptor.hpp"
#include "drivers/compx/compx_protocol.hpp"

#include <algorithm>
#include <chrono>
#include <random>
#include <set>
#include <thread>

namespace geartune::compx {

namespace {

constexpr int kWaitSliceMs = 50;
// Zaopin exposes six levels even though the CompX memory layout reserves eight.
constexpr size_t kMaxDpiLevels = 6;
constexpr uint16_t kDpiCount = 0x02;
constexpr uint16_t kDpiActive = 0x04;
constexpr uint16_t kDpiValues = 0x0C;
constexpr uint16_t kDpiColors = 0x2C;

std::optional<std::vector<uint8_t>> send_and_receive(HidSession& session,
                                                     const Packet& packet,
                                                     const DriverOptions& options,
                                                     std::string& error,
                                                     bool* sent = nullptr) {
    if (!error.empty()) {
        return std::nullopt;
    }
    const std::vector<uint8_t> raw_req(packet.begin(), packet.end());

    for (int attempt = 0; attempt < std::max(1, options.max_retries); ++attempt) {
        for (int delay = options.inter_packet_delay_ms; delay > 0; delay -= kWaitSliceMs) {
            if (options.stop_token.stop_requested()) {
                return std::nullopt;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(std::min(delay, kWaitSliceMs)));
        }
        if (options.stop_token.stop_requested()) {
            return std::nullopt;
        }
        error.clear();
        if (!session.write_report(raw_req, error)) {
            if (error.empty()) {
                continue;
            }
            return std::nullopt;
        }
        if (sent) {
            *sent = true;
        }

        const auto deadline = std::chrono::steady_clock::now() +
                              std::chrono::milliseconds(options.reply_timeout_ms);
        while (!options.stop_token.stop_requested() && std::chrono::steady_clock::now() < deadline) {
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                                       deadline - std::chrono::steady_clock::now())
                                       .count();
            const int slice_ms = static_cast<int>(std::clamp<long long>(remaining, 1, kWaitSliceMs));
            error.clear();
            auto reply = session.read_report(slice_ms, error);
            if (!reply && !error.empty()) {
                return std::nullopt;
            }
            if (reply && validate_reply_packet(*reply, packet)) {
                return reply;
            }
        }
    }

    return std::nullopt;
}

std::vector<uint8_t> read_core_flash_block(HidSession& session,
                                            const DriverOptions& options,
                                            std::string& error) {
    std::vector<uint8_t> flash;
    flash.reserve(kCoreFlashBytes);

    for (uint16_t addr = 0; addr < kCoreFlashBytes; addr += 10) {
        const uint8_t chunk_len = static_cast<uint8_t>(
            std::min<size_t>(10, kCoreFlashBytes - addr));
        auto req = build_read_flash_packet(addr, chunk_len);
        if (!req.has_value()) {
            error = "Failed to build read-flash packet";
            break;
        }
        auto reply = send_and_receive(session, *req, options, error);
        if (!reply) {
            break;
        }
        flash.insert(flash.end(), reply->begin() + 6, reply->begin() + 6 + chunk_len);
    }

    return flash;
}

} // namespace

std::vector<DpiValue> valid_dpi_slots(const DeviceSnapshot& snapshot) {
    const auto& flash = snapshot.settings.raw_config_flash;
    std::vector<DpiValue> slots;
    if (flash.size() != kCoreFlashBytes) {
        return slots;
    }
    for (size_t i = 0; i < kMaxDpiLevels; ++i) {
        const auto* raw = &flash[kDpiValues + i * 4];
        const auto dpi = decode_paw3950_dpi(raw);
        if (!dpi.checksum_ok || !encode_paw3950_dpi(dpi.x_dpi, dpi.y_dpi) ||
            !verify_group_checksum(&flash[kDpiColors + i * 4], 4)) {
            break;
        }
        slots.push_back({dpi.x_dpi, dpi.y_dpi});
    }
    return slots;
}

std::optional<DpiConfig> editable_dpi(const DeviceSnapshot& snapshot) {
    const auto& id = snapshot.identity;
    const auto& settings = snapshot.settings;
    if (snapshot.link_state != LinkState::Online || !snapshot.read_only_enforced ||
        id.driver_id != "compx_zaopin" || id.vendor_id != kVendorId || id.product_id != 0xF517 ||
        id.hidraw_path.empty() || id.connection_mode != ConnectionMode::Wireless8K ||
        id.device_type_code != 5 || id.cid != 7 || id.sensor_name != "PAW3950" ||
        !settings.active_profile || settings.raw_config_flash.size() != kCoreFlashBytes ||
        settings.invalid_field_checksums != 0 || settings.valid_field_checksums <= 0) {
        return std::nullopt;
    }

    // The vendor confirms MID 14's DPI format but not its retail name.
    // This exception is limited to DPI and never changes backup eligibility.
    const bool z2_max = id.mid == 5 && id.exact_model_verified && snapshot.warnings.empty();
    const bool mid14 = id.mid == 14 && !id.exact_model_verified && snapshot.warnings.size() == 1 &&
                       snapshot.warnings.front() == "exact_model_unconfirmed";
    if (!z2_max && !mid14) {
        return std::nullopt;
    }

    const auto decoded = decode_core_flash(settings.raw_config_flash, true);
    auto slots = valid_dpi_slots(snapshot);
    const auto count = settings.dpi_stages.size();
    if (decoded.invalid_field_checksums || !decoded.active_dpi_stage ||
        decoded.active_dpi_stage != settings.active_dpi_stage || decoded.dpi_stage_count != settings.dpi_stage_count ||
        count != decoded.dpi_stages.size() || count > slots.size()) {
        return std::nullopt;
    }
    slots.resize(count);
    for (size_t i = 0; i < count; ++i) {
        const auto& stage = settings.dpi_stages[i];
        if (stage.index != static_cast<int>(i) || !stage.has_dpi() || !stage.color_checksum_ok ||
            slots[i] != DpiValue{stage.x_dpi, stage.y_dpi}) {
            return std::nullopt;
        }
    }
    return DpiConfig{*decoded.active_dpi_stage, std::move(slots)};
}

CompxDriver::CompxDriver(std::shared_ptr<HidTransport> transport, DriverOptions options)
    : transport_(std::move(transport)), options_(options) {}

std::vector<DeviceSnapshot> CompxDriver::probe_all_readonly() const {
    std::vector<DeviceSnapshot> snapshots;
    if (!transport_ || options_.stop_token.stop_requested()) {
        return snapshots;
    }

    const auto nodes = transport_->enumerate_by_vid(kVendorId);
    std::set<uint16_t> permission_reported_pids;

    for (const auto& node : nodes) {
        if (options_.stop_token.stop_requested()) {
            break;
        }
        if (!is_known_zaopin_pid(node.product_id)) {
            continue;
        }

        const bool descriptor_matches =
            !node.report_descriptor.empty() &&
            has_hid_collection(node.report_descriptor, kUsagePage, kUsage, kReportId, kPacketSize - 1);

        if (!node.report_descriptor.empty() && !descriptor_matches) {
            continue;
        }

        if (node.permission_denied) {
            // Without hidraw access we still report one permission-denied entry per PID
            // so the user sees the Fedora udev rule instructions immediately.
            if (permission_reported_pids.insert(node.product_id).second) {
                DeviceSnapshot denied;
                denied.identity.driver_id = driver_id();
                denied.identity.vendor_id = node.vendor_id;
                denied.identity.product_id = node.product_id;
                denied.identity.hidraw_path = node.path;
                denied.identity.model_name = "CompX / ZAOPIN Mouse";
                denied.link_state = LinkState::PermissionDenied;
                denied.read_only_enforced = true;
                denied.status_detail = "hidraw_permission_denied";
                snapshots.push_back(std::move(denied));
            }
            continue;
        }

        if (!descriptor_matches) {
            continue;
        }

        snapshots.push_back(probe_node_readonly(node));
    }

    return snapshots;
}

DpiWriteResult CompxDriver::apply_dpi(const DeviceSnapshot& expected, const DpiConfig& requested) const {
    const auto current = editable_dpi(expected);
    const auto slots = valid_dpi_slots(expected);
    const auto count = requested.stages.size();
    if (!current || count == 0 || count > slots.size() ||
        requested.active < 0 || static_cast<size_t>(requested.active) >= count) {
        return DpiWriteResult::Invalid;
    }

    // Validate the entire edit before sending anything. Keep disabled levels and
    // all colour bytes intact so that increasing the count restores those slots.
    auto memory = expected.settings.raw_config_flash;
    std::vector<Packet> changes;
    auto queue = [&](uint16_t address, const auto& bytes) {
        if (std::equal(bytes.begin(), bytes.end(), memory.begin() + address)) {
            return true;
        }
        const auto packet = build_write_flash_packet(address, {bytes.begin(), bytes.end()}, true);
        if (!packet) {
            return false;
        }
        changes.push_back(*packet);
        return true;
    };
    for (size_t i = 0; i < count; ++i) {
        const auto& stage = requested.stages[i];
        // The firmware can use alternate multiplier bits for the same DPI.
        if (stage == slots[i]) {
            continue;
        }
        const auto bytes = encode_paw3950_dpi(stage.x, stage.y);
        if (!bytes || !queue(kDpiValues + i * 4, *bytes)) {
            return DpiWriteResult::Invalid;
        }
    }
    // Every intermediate state must have active < count, even if power is lost.
    const auto active = encode_checked_pair(static_cast<uint8_t>(requested.active));
    const auto levels = encode_checked_pair(static_cast<uint8_t>(count));
    const bool shrinking = count < current->stages.size();
    if ((shrinking && !queue(kDpiActive, active)) || !queue(kDpiCount, levels) ||
        (!shrinking && !queue(kDpiActive, active))) {
        return DpiWriteResult::Invalid;
    }
    if (changes.empty()) {
        return DpiWriteResult::Success;
    }
    if (!transport_ || options_.stop_token.stop_requested()) {
        return DpiWriteResult::Failed;
    }

    const auto& id = expected.identity;
    const auto nodes = transport_->enumerate_by_vid(kVendorId);
    const HidDeviceNode* target = nullptr;
    for (const auto& node : nodes) {
        if (node.vendor_id != id.vendor_id || node.product_id != id.product_id ||
            !has_hid_collection(node.report_descriptor, kUsagePage, kUsage, kReportId, kPacketSize - 1)) {
            continue;
        }
        if (target || node.path != id.hidraw_path || !node.accessible || node.permission_denied) {
            return DpiWriteResult::Changed;
        }
        target = &node;
    }
    if (!target) {
        return DpiWriteResult::Changed;
    }
    bool denied = false;
    std::string error;
    auto session = transport_->open(*target, denied, error);
    if (!session) {
        return DpiWriteResult::Changed;
    }

    // Keep a single file descriptor from the fresh handshake to the final readback.
    auto matches = [&]() {
        const auto fresh = probe_node_readonly(*target, session.get());
        return editable_dpi(fresh) && fresh.identity.mid == id.mid &&
               fresh.identity.mouse_firmware == id.mouse_firmware &&
               fresh.identity.receiver_firmware == id.receiver_firmware &&
               fresh.settings.active_profile == expected.settings.active_profile &&
               fresh.settings.raw_config_flash == memory;
    };
    if (!matches()) {
        return DpiWriteResult::Changed;
    }
    auto confirm = [&](uint8_t command, int value) {
        const auto request = build_request_packet(command, 0, {});
        const auto reply = request ? send_and_receive(*session, *request, options_, error) : std::nullopt;
        return reply && (*reply)[5] >= 1 && (*reply)[6] == value;
    };
    auto check_field = [&](uint16_t address, uint8_t length) {
        const auto read = build_read_flash_packet(address, length);
        const auto reply = read ? send_and_receive(*session, *read, options_, error) : std::nullopt;
        const auto first = memory.begin() + address;
        return reply && std::equal(first, first + length, reply->begin() + 6);
    };
    DriverOptions once = options_;
    once.max_retries = 1;
    bool started = false;
    for (const auto& packet : changes) {
        const uint16_t address = (static_cast<uint16_t>(packet[3]) << 8) | packet[4];
        const uint8_t length = packet[5];
        // A physical DPI button can change the active level between packets.
        if (!confirm(kCmdMouseOnline, 1) || !confirm(kCmdGetProfile, *expected.settings.active_profile) ||
            (address >= kDpiValues && !check_field(address, length)) || !check_field(kDpiCount, 4)) {
            return started ? DpiWriteResult::Failed : DpiWriteResult::Changed;
        }
        // A missing echo does not mean the mouse ignored the write. Never replay it.
        started = true;
        const auto echo = send_and_receive(*session, packet, once, error);
        if (!echo || !verify_write_echo(packet, *echo)) {
            return DpiWriteResult::Failed;
        }
        std::copy_n(packet.begin() + 6, length, memory.begin() + address);
        if (!check_field(address, length)) {
            return DpiWriteResult::Failed;
        }
    }
    return matches() ? DpiWriteResult::Success : DpiWriteResult::Failed;
}

DeviceSnapshot CompxDriver::probe_node_readonly(const HidDeviceNode& node, HidSession* session) const {
    DeviceSnapshot snap;
    snap.identity.driver_id = driver_id();
    snap.identity.vendor_id = node.vendor_id;
    snap.identity.product_id = node.product_id;
    snap.identity.hidraw_path = node.path;
    snap.identity.model_name = "CompX / ZAOPIN Mouse";
    snap.read_only_enforced = true;

    std::unique_ptr<HidSession> opened;
    std::string error;
    if (!session) {
        bool permission_denied = false;
        opened = transport_->open(node, permission_denied, error);
        if (!opened) {
            snap.link_state = permission_denied ? LinkState::PermissionDenied : LinkState::Error;
            snap.status_detail = permission_denied ? "hidraw_permission_denied" : error;
            return snap;
        }
        session = opened.get();
    }

    auto record_failure = [&]() {
        if (error.empty() && !options_.stop_token.stop_requested()) {
            return false;
        }
        snap.link_state = LinkState::Error;
        snap.status_detail = error.empty() ? "probe_cancelled" : error;
        return true;
    };

    // 1. Handshake (0x01) -> CID, MID, device type.
    std::random_device rd;
    const uint32_t nonce = (static_cast<uint32_t>(rd()) ^ 0xA5C35A3Cu);
    const auto hs_req = build_handshake_packet(nonce);
    auto hs_reply = hs_req ? send_and_receive(*session, *hs_req, options_, error) : std::nullopt;
    if (record_failure()) {
        return snap;
    }
    if (!hs_reply || (*hs_reply)[5] < 7) {
        snap.link_state = LinkState::Error;
        snap.status_detail = hs_reply ? "handshake_invalid_reply" : "handshake_no_reply";
        return snap;
    }

    const uint8_t cid = (*hs_reply)[10];
    const uint8_t mid = (*hs_reply)[11];
    const uint8_t dev_type = (*hs_reply)[12];
    snap.identity.cid = cid;
    snap.identity.mid = mid;
    snap.identity.device_type_code = dev_type;
    snap.identity.connection_mode = decode_connection_mode(dev_type);

    if (cid == 0 && mid == 0) {
        snap.link_state = LinkState::Sleeping;
        snap.status_detail = "mouse_asleep_or_unpaired";
        return snap;
    }

    const auto known = lookup_zaopin_model(cid, mid);
    if (!known) {
        snap.identity.model_name = "Unknown CompX Device (CID " + std::to_string(cid) +
                                   ", MID " + std::to_string(mid) + ")";
        snap.link_state = LinkState::ProtocolMismatch;
        snap.status_detail = "unrecognized_cid_mid";
        snap.warnings.push_back("unrecognized_compx_identity_no_writes_allowed");
        return snap;
    }
    snap.identity.model_name = known->name;
    snap.identity.sensor_name = known->sensor;
    snap.identity.exact_model_verified = known->exact_model_verified;

    auto query = [&](uint8_t command) {
        const auto request = build_request_packet(command, 0, {});
        return request ? send_and_receive(*session, *request, options_, error) : std::nullopt;
    };

    // 2. Only a receiver needs to confirm the radio link.
    const auto mode = snap.identity.connection_mode;
    const bool wired = mode == ConnectionMode::Wired1K || mode == ConnectionMode::Wired2K ||
                       mode == ConnectionMode::Wired4K || mode == ConnectionMode::Wired8K;
    if (!wired) {
        const auto online = query(kCmdMouseOnline);
        if (record_failure()) {
            return snap;
        }
        if (!online || (*online)[5] < 1) {
            snap.link_state = LinkState::Error;
            snap.status_detail = online ? "online_invalid_reply" : "online_no_reply";
            return snap;
        }
        if ((*online)[6] == 0) {
            snap.link_state = LinkState::Sleeping;
            snap.status_detail = "mouse_asleep";
            return snap;
        }
    }

    snap.link_state = LinkState::Online;
    snap.status_detail = "ok";
    if (!known->exact_model_verified) {
        snap.warnings.push_back("exact_model_unconfirmed");
    }

    // 3. Battery (0x04).
    if (auto bat = query(kCmdBattery); bat && (*bat)[5] >= 2 && (*bat)[6] <= 100) {
        snap.battery.percent = static_cast<int>((*bat)[6]);
        if ((*bat)[7] == 0 || (*bat)[7] == 1) {
            snap.battery.charging = ((*bat)[7] == 1);
        }
        if ((*bat)[5] >= 4) {
            const int mv = (static_cast<int>((*bat)[8]) << 8) | static_cast<int>((*bat)[9]);
            if (mv >= 2500 && mv <= 5000) {
                snap.battery.voltage_mv = mv;
            }
        }
    }

    // 4. Optional metadata: firmware versions, active profile, long-range mode.
    if (auto fw = query(kCmdFirmwareVersion); fw && (*fw)[5] >= 2) {
        snap.identity.mouse_firmware = format_firmware_version((*fw)[6], (*fw)[7], 16);
    }
    if (!wired) {
        if (auto fw = query(kCmdReceiverFirmware); fw && (*fw)[5] >= 2) {
            snap.identity.receiver_firmware = format_firmware_version((*fw)[6], (*fw)[7], 10);
        }
    }
    if (auto prof = query(kCmdGetProfile); prof && (*prof)[5] >= 1) {
        snap.settings.active_profile = static_cast<int>((*prof)[6]);
    }
    if (auto lr = query(kCmdGetLongRange); lr && (*lr)[5] >= 1) {
        snap.settings.long_range_mode = ((*lr)[6] != 0);
    }
    if (record_failure()) {
        return snap;
    }

    // 5. Read-only core flash memory [0x0000..0x00BF].
    auto flash = read_core_flash_block(*session, options_, error);
    // A caller-supplied session is doing DPI verification. Do not change driver mode there.
    if (opened && known->exact_model_verified && flash.empty() && error.empty() &&
        !options_.stop_token.stop_requested()) {
        // Per hrtz protocol docs, some CompX mice require PC driver active (0x02=[1])
        // during readback and reset (0x02=[0]) immediately after.
        const auto on = build_request_packet(kCmdPcDriverStatus, 0, {1});
        const auto off = build_request_packet(kCmdPcDriverStatus, 0, {0});
        bool sent = false;
        if (on && off && send_and_receive(*session, *on, options_, error, &sent)) {
            flash = read_core_flash_block(*session, options_, error);
        } else if (sent) {
            snap.warnings.push_back("driver_activation_unconfirmed");
        }
        if (sent) {
            // Even a lost activation echo can leave the mode on. Bound cleanup on shutdown.
            DriverOptions cleanup = options_;
            cleanup.stop_token = {};
            cleanup.inter_packet_delay_ms = std::min(cleanup.inter_packet_delay_ms, kWaitSliceMs);
            cleanup.reply_timeout_ms = std::min(cleanup.reply_timeout_ms, 100);
            cleanup.max_retries = std::min(cleanup.max_retries, 2);
            std::string cleanup_error;
            if (!send_and_receive(*session, *off, cleanup, cleanup_error)) {
                snap.warnings.push_back("driver_deactivation_unconfirmed");
                if (error.empty()) {
                    error = cleanup_error;
                }
            }
        }
    }

    if (flash.size() == kCoreFlashBytes) {
        auto settings = decode_core_flash(flash, known->supports_paw3950_dpi);
        settings.active_profile = snap.settings.active_profile;
        settings.long_range_mode = snap.settings.long_range_mode;
        snap.settings = std::move(settings);
        if (!snap.settings.dpi_stage_count) {
            snap.warnings.push_back("invalid_dpi_stage_count");
        } else if (!snap.settings.active_dpi_stage) {
            snap.warnings.push_back("invalid_active_dpi_stage");
        }
        if (!known->supports_paw3950_dpi) {
            snap.warnings.push_back("paw3311_dpi_unavailable");
        }
        if (snap.settings.invalid_field_checksums > 0) {
            snap.warnings.push_back("some_flash_field_checksums_failed_verify_before_writes");
        }
    } else {
        snap.settings.raw_config_flash = std::move(flash);
        snap.status_detail = "flash_read_unavailable";
        snap.warnings.push_back("flash_read_unavailable");
    }
    record_failure();

    return snap;
}

} // namespace geartune::compx
