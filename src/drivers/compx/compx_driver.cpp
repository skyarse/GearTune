#include "drivers/compx/compx_driver.hpp"

#include "core/hid_descriptor.hpp"
#include "drivers/compx/compx_protocol.hpp"

#include <chrono>
#include <random>
#include <set>
#include <thread>

namespace geartune::compx {

namespace {

std::optional<std::vector<uint8_t>> send_and_receive(HidSession& session,
                                                     const Packet& packet,
                                                     const DriverOptions& options,
                                                     std::string& last_error) {
    const std::vector<uint8_t> raw_req(packet.begin(), packet.end());

    for (int attempt = 0; attempt < std::max(1, options.max_retries); ++attempt) {
        if (options.inter_packet_delay_ms > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(options.inter_packet_delay_ms));
        }

        if (!session.write_report(raw_req, last_error)) {
            continue;
        }

        const auto deadline = std::chrono::steady_clock::now() +
                              std::chrono::milliseconds(options.reply_timeout_ms);
        while (std::chrono::steady_clock::now() < deadline) {
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                                       deadline - std::chrono::steady_clock::now())
                                       .count();
            const int slice_ms = static_cast<int>(std::min<long long>(150, std::max<long long>(1, remaining)));
            auto reply = session.read_report(slice_ms, last_error);
            if (reply.has_value() && validate_reply_packet(*reply, packet[1])) {
                return reply;
            }
        }
    }

    return std::nullopt;
}

std::optional<std::vector<uint8_t>> read_core_flash_block(HidSession& session,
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
            return std::nullopt;
        }
        auto reply = send_and_receive(session, *req, options, error);
        if (!reply.has_value() || (*reply)[5] < chunk_len) {
            return std::nullopt;
        }
        flash.insert(flash.end(), reply->begin() + 6, reply->begin() + 6 + chunk_len);
    }

    return flash;
}

} // namespace

CompxDriver::CompxDriver(std::shared_ptr<HidTransport> transport, DriverOptions options)
    : transport_(std::move(transport)), options_(options) {}

std::vector<DeviceSnapshot> CompxDriver::probe_all_readonly() const {
    std::vector<DeviceSnapshot> snapshots;
    if (!transport_) {
        return snapshots;
    }

    const auto nodes = transport_->enumerate_by_vid(kVendorId);
    std::set<uint16_t> permission_reported_pids;

    for (const auto& node : nodes) {
        if (!is_known_zaopin_pid(node.product_id)) {
            continue;
        }

        const bool descriptor_matches =
            !node.report_descriptor.empty() &&
            has_hid_collection(node.report_descriptor, kUsagePage, kUsage, kReportId);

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
                denied.identity.model_name =
                    (node.product_id == 0xF517) ? "ZAOPIN Z2 Max" : "CompX / ZAOPIN Mouse";
                denied.identity.sensor_name = (node.product_id == 0xF517) ? "PAW3950" : "";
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

DeviceSnapshot CompxDriver::probe_node_readonly(const HidDeviceNode& node) const {
    DeviceSnapshot snap;
    snap.identity.driver_id = driver_id();
    snap.identity.vendor_id = node.vendor_id;
    snap.identity.product_id = node.product_id;
    snap.identity.hidraw_path = node.path;
    snap.identity.model_name =
        (node.product_id == 0xF517) ? "ZAOPIN Z2 Max" : "CompX / ZAOPIN Mouse";
    snap.read_only_enforced = true;

    bool permission_denied = false;
    std::string error;
    auto session = transport_->open(node.path, permission_denied, error);
    if (!session) {
        snap.link_state = permission_denied ? LinkState::PermissionDenied : LinkState::Error;
        snap.status_detail = permission_denied ? "hidraw_permission_denied" : error;
        return snap;
    }

    // 1. Handshake (0x01) -> CID, MID, device type.
    std::random_device rd;
    const uint32_t nonce = (static_cast<uint32_t>(rd()) ^ 0xA5C35A3Cu);
    const auto hs_req = build_handshake_packet(nonce);
    auto hs_reply = hs_req ? send_and_receive(*session, *hs_req, options_, error) : std::nullopt;
    if (!hs_reply.has_value() || (*hs_reply)[5] < 7) {
        snap.link_state = LinkState::Sleeping;
        snap.status_detail = "handshake_no_reply";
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

    bool supports_paw3950_dpi = true;
    if (auto known = lookup_zaopin_model(cid, mid)) {
        snap.identity.model_name = known->name;
        snap.identity.sensor_name = known->sensor;
        supports_paw3950_dpi = known->supports_paw3950_dpi;
        snap.identity.exact_model_verified = true;
    } else if (is_zaopin_z2_max(node.product_id, cid, mid)) {
        snap.identity.model_name = "ZAOPIN Z2 Max";
        snap.identity.sensor_name = "PAW3950";
        snap.identity.exact_model_verified = true;
    } else {
        snap.identity.model_name = "Unknown CompX Device (CID " + std::to_string(cid) +
                                   ", MID " + std::to_string(mid) + ")";
        snap.link_state = LinkState::ProtocolMismatch;
        snap.status_detail = "unrecognized_cid_mid";
        snap.warnings.push_back("unrecognized_compx_identity_no_writes_allowed");
        return snap;
    }

    // 2. Online check (0x03).
    const auto online_req = build_request_packet(kCmdMouseOnline, 0, {}, false);
    auto online_reply = online_req ? send_and_receive(*session, *online_req, options_, error) : std::nullopt;
    if (!online_reply.has_value() || (*online_reply)[5] < 1 || (*online_reply)[6] == 0) {
        snap.link_state = LinkState::Sleeping;
        snap.status_detail = "mouse_asleep";
        return snap;
    }

    snap.link_state = LinkState::Online;
    snap.status_detail = "ok";

    // 3. Battery (0x04).
    if (auto bat_req = build_request_packet(kCmdBattery, 0, {}, false)) {
        if (auto bat = send_and_receive(*session, *bat_req, options_, error)) {
            if ((*bat)[5] >= 2 && (*bat)[6] <= 100) {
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
        }
    }

    // 4. Optional metadata: firmware versions, active profile, long-range mode.
    if (auto fw_req = build_request_packet(kCmdFirmwareVersion, 0, {}, false)) {
        if (auto fw = send_and_receive(*session, *fw_req, options_, error); fw && (*fw)[5] >= 2) {
            snap.identity.mouse_firmware = format_firmware_version((*fw)[6], (*fw)[7]);
        }
    }
    if (auto rfw_req = build_request_packet(kCmdReceiverFirmware, 0, {}, false)) {
        if (auto rfw = send_and_receive(*session, *rfw_req, options_, error); rfw && (*rfw)[5] >= 2) {
            snap.identity.receiver_firmware = format_firmware_version((*rfw)[6], (*rfw)[7]);
        }
    }
    if (auto prof_req = build_request_packet(kCmdGetProfile, 0, {}, false)) {
        if (auto prof = send_and_receive(*session, *prof_req, options_, error); prof && (*prof)[5] >= 1) {
            snap.settings.active_profile = static_cast<int>((*prof)[6]);
        }
    }
    if (auto lr_req = build_request_packet(kCmdGetLongRange, 0, {}, false)) {
        if (auto lr = send_and_receive(*session, *lr_req, options_, error); lr && (*lr)[5] >= 1) {
            snap.settings.long_range_mode = ((*lr)[6] != 0);
        }
    }

    // 5. Read-only core flash memory [0x0000..0x00BF].
    auto flash = read_core_flash_block(*session, options_, error);
    if (!flash.has_value()) {
        // Per hrtz protocol docs, some CompX mice require PC driver active (0x02=[1])
        // during readback and reset (0x02=[0]) immediately after.
        if (auto on_req = build_request_packet(kCmdPcDriverStatus, 0, {1}, false)) {
            send_and_receive(*session, *on_req, options_, error);
            flash = read_core_flash_block(*session, options_, error);
            if (auto off_req = build_request_packet(kCmdPcDriverStatus, 0, {0}, false)) {
                send_and_receive(*session, *off_req, options_, error);
            }
        }
    }

    if (flash.has_value()) {
        const auto saved_profile = snap.settings.active_profile;
        const auto saved_lr = snap.settings.long_range_mode;
        snap.settings = decode_core_flash(*flash, supports_paw3950_dpi);
        snap.settings.active_profile = saved_profile;
        snap.settings.long_range_mode = saved_lr;
        if (snap.settings.invalid_field_checksums > 0) {
            snap.warnings.push_back("some_flash_field_checksums_failed_verify_before_writes");
        }
    } else {
        snap.warnings.push_back("flash_read_unavailable");
    }

    return snap;
}

} // namespace geartune::compx
