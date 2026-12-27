#pragma once

#include "core/device.hpp"
#include "core/hid_transport.hpp"

#include <memory>
#include <optional>
#include <stop_token>
#include <vector>

namespace geartune::compx {

struct DriverOptions {
    int inter_packet_delay_ms = 10;
    int reply_timeout_ms = 600;
    int max_retries = 3;
    std::stop_token stop_token{};
};

struct DpiValue {
    int x;
    int y;
    bool operator==(const DpiValue&) const = default;
};

struct DpiConfig {
    int active = -1; // Zero-based index in stages.
    std::vector<DpiValue> stages;
    bool operator==(const DpiConfig&) const = default;
};

enum class DpiWriteResult { Success, Invalid, Changed, Failed };

// Valid slots also include any consecutive, previously configured hidden levels.
std::vector<DpiValue> valid_dpi_slots(const DeviceSnapshot& snapshot);
std::optional<DpiConfig> editable_dpi(const DeviceSnapshot& snapshot);

class CompxDriver final : public DeviceDriver {
public:
    explicit CompxDriver(std::shared_ptr<HidTransport> transport,
                         DriverOptions options = {});

    std::string driver_id() const override { return "compx_zaopin"; }
    std::string display_name() const override { return "CompX / ZAOPIN"; }

    std::vector<DeviceSnapshot> probe_all_readonly() const override;
    DpiWriteResult apply_dpi(const DeviceSnapshot& expected, const DpiConfig& requested) const;

private:
    DeviceSnapshot probe_node_readonly(const HidDeviceNode& node, HidSession* session = nullptr) const;

    std::shared_ptr<HidTransport> transport_;
    DriverOptions options_;
};

} // namespace geartune::compx
