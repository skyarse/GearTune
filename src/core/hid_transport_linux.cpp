#include "core/hid_transport.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <linux/hidraw.h>
#include <linux/input.h>
#include <poll.h>
#include <sstream>
#include <sys/ioctl.h>
#include <unistd.h>

namespace geartune {

namespace {

namespace fs = std::filesystem;

struct UeventInfo {
    uint16_t vendor_id = 0;
    uint16_t product_id = 0;
    std::string hid_name;
    bool valid = false;
};

UeventInfo parse_uevent(const fs::path& uevent_path) {
    UeventInfo info;
    std::ifstream in(uevent_path);
    if (!in.is_open()) {
        return info;
    }

    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("HID_ID=", 0) == 0) {
            // Format: HID_ID=0003:00003554:0000F517
            std::string rest = line.substr(7);
            std::replace(rest.begin(), rest.end(), ':', ' ');
            std::istringstream iss(rest);
            unsigned int bus = 0;
            unsigned int vid = 0;
            unsigned int pid = 0;
            if ((iss >> std::hex >> bus >> vid >> pid) && bus == BUS_USB &&
                vid <= UINT16_MAX && pid <= UINT16_MAX) {
                info.vendor_id = static_cast<uint16_t>(vid);
                info.product_id = static_cast<uint16_t>(pid);
                info.valid = true;
            }
        } else if (line.rfind("HID_NAME=", 0) == 0) {
            info.hid_name = line.substr(9);
        }
    }
    return info;
}

std::vector<uint8_t> read_sysfs_descriptor(const fs::path& desc_path) {
    std::ifstream in(desc_path, std::ios::binary);
    if (!in.is_open()) {
        return {};
    }
    // A sysfs file can disappear after open. istream::read records the error
    // in the stream, whereas direct streambuf iteration can throw on unplug.
    std::vector<uint8_t> descriptor(HID_MAX_DESCRIPTOR_SIZE + 1);
    in.read(reinterpret_cast<char*>(descriptor.data()), descriptor.size());
    if (in.bad() || !in.eof()) {
        return {};
    }
    descriptor.resize(static_cast<size_t>(in.gcount()));
    return descriptor;
}

std::vector<uint8_t> read_ioctl_descriptor(int fd) {
    int desc_size = 0;
    if (ioctl(fd, HIDIOCGRDESCSIZE, &desc_size) < 0 || desc_size <= 0 ||
        desc_size > HID_MAX_DESCRIPTOR_SIZE) {
        return {};
    }
    hidraw_report_descriptor desc{};
    desc.size = static_cast<uint32_t>(desc_size);
    if (ioctl(fd, HIDIOCGRDESC, &desc) < 0 || desc.size != static_cast<uint32_t>(desc_size)) {
        return {};
    }
    return std::vector<uint8_t>(desc.value, desc.value + desc.size);
}

class LinuxHidrawSession final : public HidSession {
public:
    explicit LinuxHidrawSession(int fd) : fd_(fd) {}

    ~LinuxHidrawSession() override {
        if (fd_ >= 0) {
            close(fd_);
        }
    }

    bool write_report(const std::vector<uint8_t>& report, std::string& error) override {
        error.clear();
        if (fd_ < 0) {
            error = "HID handle is closed";
            return false;
        }
        const ssize_t written = ::write(fd_, report.data(), report.size());
        if (written < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
                return false;
            }
            error = std::string("hidraw write failed: ") + std::strerror(errno);
            return false;
        }
        if (static_cast<size_t>(written) != report.size()) {
            error = "Incomplete hidraw write";
            return false;
        }
        return true;
    }

    std::optional<std::vector<uint8_t>> read_report(int timeout_ms, std::string& error) override {
        error.clear();
        if (fd_ < 0) {
            error = "HID handle is closed";
            return std::nullopt;
        }

        pollfd pfd{};
        pfd.fd = fd_;
        pfd.events = POLLIN;
        const int ready = ::poll(&pfd, 1, std::max(1, timeout_ms));
        if (ready < 0) {
            if (errno == EINTR) {
                return std::nullopt;
            }
            error = std::string("hidraw poll failed: ") + std::strerror(errno);
            return std::nullopt;
        }
        if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) {
            error = "HID device disconnected or unavailable";
            return std::nullopt;
        }
        if (!(pfd.revents & POLLIN)) {
            return std::nullopt;
        }

        std::vector<uint8_t> buf(128, 0);
        const ssize_t n = ::read(fd_, buf.data(), buf.size());
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
                return std::nullopt;
            }
            error = std::string("hidraw read failed: ") + std::strerror(errno);
            return std::nullopt;
        }
        if (n == 0) {
            error = "HID device disconnected";
            return std::nullopt;
        }
        buf.resize(static_cast<size_t>(n));
        return buf;
    }

private:
    int fd_ = -1;
};

class LinuxHidrawTransport final : public HidTransport {
public:
    std::vector<HidDeviceNode> enumerate_by_vid(uint16_t vendor_id) const override {
        std::vector<HidDeviceNode> nodes;
        const fs::path sys_hidraw("/sys/class/hidraw");
        std::error_code ec;
        for (fs::directory_iterator entry(sys_hidraw, ec), end; !ec && entry != end; entry.increment(ec)) {
            const std::string name = entry->path().filename().string();
            if (name.rfind("hidraw", 0) != 0) {
                continue;
            }

            const fs::path dev_dir = entry->path() / "device";
            const UeventInfo uevent = parse_uevent(dev_dir / "uevent");
            if (!uevent.valid || uevent.vendor_id != vendor_id) {
                continue;
            }

            HidDeviceNode node;
            node.path = "/dev/" + name;
            node.vendor_id = uevent.vendor_id;
            node.product_id = uevent.product_id;
            node.hid_name = uevent.hid_name;

            const int fd = ::open(node.path.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
            if (fd >= 0) {
                node.accessible = true;
                node.report_descriptor = read_ioctl_descriptor(fd);
                ::close(fd);
            } else if (errno == EACCES || errno == EPERM) {
                node.permission_denied = true;
                node.report_descriptor = read_sysfs_descriptor(dev_dir / "report_descriptor");
            } else {
                continue;
            }

            nodes.push_back(std::move(node));
        }

        std::sort(nodes.begin(), nodes.end(), [](const HidDeviceNode& a, const HidDeviceNode& b) {
            return a.path < b.path;
        });
        return nodes;
    }

    std::unique_ptr<HidSession> open(const HidDeviceNode& node,
                                     bool& permission_denied,
                                     std::string& error) const override {
        error.clear();
        permission_denied = false;
        const int fd = ::open(node.path.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) {
            if (errno == EACCES || errno == EPERM) {
                permission_denied = true;
            }
            error = std::string("Cannot open ") + node.path + ": " + std::strerror(errno);
            return nullptr;
        }
        auto session = std::make_unique<LinuxHidrawSession>(fd);
        // A hidraw number can be recycled between enumeration and this open.
        hidraw_devinfo info{};
        if (ioctl(fd, HIDIOCGRAWINFO, &info) < 0 || info.bustype != BUS_USB ||
            static_cast<uint16_t>(info.vendor) != node.vendor_id ||
            static_cast<uint16_t>(info.product) != node.product_id ||
            node.report_descriptor.empty() || read_ioctl_descriptor(fd) != node.report_descriptor) {
            error = "HID device changed or unavailable: " + node.path;
            return nullptr;
        }
        return session;
    }
};

} // namespace

std::shared_ptr<HidTransport> create_linux_hidraw_transport() {
    return std::make_shared<LinuxHidrawTransport>();
}

} // namespace geartune
