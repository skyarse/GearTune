#pragma once

#include "core/device.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace geartune::compx {

constexpr uint16_t kVendorId = 0x3554;
constexpr uint16_t kUsagePage = 0xFF02;
constexpr uint16_t kUsage = 0x0002;
constexpr uint8_t kReportId = 0x08;
constexpr size_t kPacketSize = 17;
constexpr uint8_t kChecksumTarget = 0x55;
constexpr size_t kCoreFlashBytes = MouseSettingsSnapshot::core_flash_bytes;

// Known CompX / Zaopin commands.
constexpr uint8_t kCmdHandshake = 0x01;
constexpr uint8_t kCmdPcDriverStatus = 0x02;
constexpr uint8_t kCmdMouseOnline = 0x03;
constexpr uint8_t kCmdBattery = 0x04;
constexpr uint8_t kCmdWriteFlash = 0x07;
constexpr uint8_t kCmdReadFlash = 0x08;
constexpr uint8_t kCmdGetProfile = 0x0E;
constexpr uint8_t kCmdSetProfile = 0x0F;
constexpr uint8_t kCmdReadIds = 0x10;
constexpr uint8_t kCmdFirmwareVersion = 0x12;
constexpr uint8_t kCmdSetDongleRgb = 0x14;
constexpr uint8_t kCmdGetDongleRgb = 0x15;
constexpr uint8_t kCmdSetLongRange = 0x16;
constexpr uint8_t kCmdGetLongRange = 0x17;
constexpr uint8_t kCmdReceiverFirmware = 0xB3;

// Hard-blocked commands that can break radio pairing, device identity, or enter DFU/test modes.
constexpr uint8_t kCmdForbiddenPairing = 0x05;
constexpr uint8_t kCmdForbiddenPairingStatus = 0x06;
constexpr uint8_t kCmdForbiddenFactoryReset = 0x09;
constexpr uint8_t kCmdForbiddenSetVidPid = 0x0B;
constexpr uint8_t kCmdForbiddenSetUsbString = 0x0C;
constexpr uint8_t kCmdForbiddenEnterDfu = 0x0D;
constexpr uint8_t kCmdForbiddenEnterMtkTest = 0x11;

using Packet = std::array<uint8_t, kPacketSize>;

struct ModelCatalogEntry {
    uint8_t cid;
    uint8_t mid;
    const char* name;
    const char* sensor;
    bool supports_paw3950_dpi;
    bool exact_model_verified = true;
    bool allow_driver_activation = true;
};

bool is_known_zaopin_pid(uint16_t product_id);
bool is_command_forbidden(uint8_t cmd);
bool is_command_readonly(uint8_t cmd);

uint8_t compute_packet_checksum(const Packet& packet);
bool validate_reply_packet(const std::vector<uint8_t>& raw, const Packet& request);

// Builds a framed 17-byte CompX request packet.
// Returns std::nullopt if the command is forbidden, exceeds payload length (10),
// or violates read-only mode or the allowed flash ranges.
std::optional<Packet> build_request_packet(uint8_t cmd,
                                           uint16_t addr,
                                           const std::vector<uint8_t>& data,
                                           bool allow_writes = false);

std::optional<Packet> build_handshake_packet(uint32_t nonce);
std::optional<Packet> build_read_flash_packet(uint16_t addr, uint8_t len);
std::optional<Packet> build_write_flash_packet(uint16_t addr,
                                               const std::vector<uint8_t>& data,
                                               bool allow_writes);
bool verify_write_echo(const Packet& sent, const std::vector<uint8_t>& received);

bool matches_z2_max_8k(const DeviceIdentity& id);
std::optional<ModelCatalogEntry> lookup_zaopin_model(const DeviceIdentity& id);
ConnectionMode decode_connection_mode(uint8_t device_type_code);
std::string format_firmware_version(uint8_t hi, uint8_t lo, int base);

bool verify_group_checksum(const uint8_t* bytes, size_t len);
std::array<uint8_t, 2> encode_checked_pair(uint8_t value);

std::optional<int> decode_polling_rate_hz(uint8_t code);
std::optional<uint8_t> encode_polling_rate_code(int hz);

struct DecodedDpi {
    int x_dpi = 0;
    int y_dpi = 0;
    bool checksum_ok = false;
};

DecodedDpi decode_paw3950_dpi(const uint8_t bytes[4]);
std::optional<std::array<uint8_t, 4>> encode_paw3950_dpi(int x_dpi, int y_dpi);

std::string describe_button_action(uint8_t type, uint8_t p1, uint8_t p2);

// Decodes the 192-byte core flash region [0x0000..0x00BF] into a structured snapshot.
MouseSettingsSnapshot decode_core_flash(const std::vector<uint8_t>& flash, bool paw3950_dpi);

} // namespace geartune::compx
