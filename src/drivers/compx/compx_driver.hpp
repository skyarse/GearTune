#pragma once

#include "core/device.hpp"
#include "core/hid_transport.hpp"

#include <memory>
#include <stop_token>
#include <vector>

namespace geartune::compx {

struct DriverOptions {
    int inter_packet_delay_ms = 10;
    int reply_timeout_ms = 600;
    int max_retries = 3;
    std::stop_token stop_token{};
};

class CompxDriver final : public DeviceDriver {
public:
    explicit CompxDriver(std::shared_ptr<HidTransport> transport,
                         DriverOptions options = {});

    std::string driver_id() const override { return "compx_zaopin"; }
    std::string display_name() const override { return "CompX / ZAOPIN"; }

    std::vector<DeviceSnapshot> probe_all_readonly() const override;

private:
    DeviceSnapshot probe_node_readonly(const HidDeviceNode& node) const;

    std::shared_ptr<HidTransport> transport_;
    DriverOptions options_;
};

} // namespace geartune::compx
