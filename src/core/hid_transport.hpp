#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace geartune {

struct HidDeviceNode {
    std::string path;
    uint16_t vendor_id = 0;
    uint16_t product_id = 0;
    std::string hid_name;
    bool accessible = false;
    bool permission_denied = false;
    std::vector<uint8_t> report_descriptor;
};

class HidSession {
public:
    virtual ~HidSession() = default;
    // On failure, a nonempty error terminates the session. A timeout or
    // interrupted operation leaves error empty so the caller can retry.
    virtual bool write_report(const std::vector<uint8_t>& report, std::string& error) = 0;
    virtual std::optional<std::vector<uint8_t>> read_report(int timeout_ms, std::string& error) = 0;
};

class HidTransport {
public:
    virtual ~HidTransport() = default;
    virtual std::vector<HidDeviceNode> enumerate_by_vid(uint16_t vendor_id) const = 0;
    virtual std::unique_ptr<HidSession> open(const HidDeviceNode& node,
                                             bool& permission_denied,
                                             std::string& error) const = 0;
};

std::shared_ptr<HidTransport> create_linux_hidraw_transport();

} // namespace geartune
