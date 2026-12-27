#include "core/hid_descriptor.hpp"
#include "core/hid_transport.hpp"

#include <cassert>
#include <cerrno>
#include <cstdarg>
#include <cstring>
#include <linux/hidraw.h>
#include <linux/input.h>
#include <sys/ioctl.h>

namespace {

using Bytes = std::vector<uint8_t>;

const Bytes descriptor{
    0x06, 0x02, 0xFF, 0x09, 0x02, 0xA1, 0x01, // Vendor Application
    0x85, 0x08, 0x75, 0x08, 0x95, 0x10,       // ID 8, 16 bytes
    0x81, 0x02, 0x91, 0x02, 0xC0              // Input, Output, End
};

bool matches(const Bytes& data) {
    return geartune::has_hid_collection(data, 0xFF02, 2, 8, 16);
}

void test_reports() {
    assert(matches(descriptor));
    assert(matches({
        0x85, 0x08, 0x75, 0x08, 0x95, 0x10,       // Globals precede Collection
        0x0B, 0x02, 0x00, 0x02, 0xFF, 0xA1, 0x01, // Extended Usage
        0xA1, 0x02, 0x81, 0x02, 0xC0,             // Nested Input
        0xA4, 0x85, 0x09, 0x81, 0x02, 0xB4,       // Push, another ID, Pop
        0x95, 0x08, 0x91, 0x02, 0x91, 0x02, 0xC0  // Two 8-byte Output fields
    }));

    auto no_id = descriptor;
    no_id.erase(no_id.begin() + 7, no_id.begin() + 9);
    assert(!matches(no_id));
    auto input_only = descriptor;
    input_only.erase(input_only.end() - 3, input_only.end() - 1);
    assert(!matches(input_only));
    auto wrong_output = descriptor;
    wrong_output.insert(wrong_output.end() - 3, {0x85, 0x09});
    assert(!matches(wrong_output));
    auto wrong_size = descriptor;
    wrong_size[12] = 15;
    assert(!matches(wrong_size));
    auto physical = descriptor;
    physical[6] = 0;
    assert(!matches(physical));
    auto truncated = descriptor;
    truncated.pop_back();
    assert(!matches(truncated));
    assert(!matches({0xFE, 0xFF, 0x23}));
    assert(!matches({0xB4}));
}

void test_reopened_device() {
    auto transport = geartune::create_linux_hidraw_transport();
    geartune::HidDeviceNode node;
    node.path = "/dev/null";
    node.vendor_id = 0x3554;
    node.product_id = 0xF517;
    node.report_descriptor = descriptor;
    bool denied = false;
    std::string error;
    auto session = transport->open(node, denied, error);
    assert(session && error.empty());
    // /dev/null immediately returns EOF. It must not be retried as a timeout.
    assert(!session->read_report(1, error) && !error.empty());

    ++node.product_id;
    assert(!transport->open(node, denied, error) && !denied && !error.empty());
    --node.product_id;
    ++node.vendor_id;
    assert(!transport->open(node, denied, error) && !denied && !error.empty());
    --node.vendor_id;
    node.report_descriptor[8] = 9;
    assert(!transport->open(node, denied, error) && !denied && !error.empty());
}

} // namespace

// The test executable alone wraps ioctl. No physical HID device is opened.
extern "C" int __wrap_ioctl(int, unsigned long request, ...) {
    va_list args;
    va_start(args, request);
    int result = 0;
    switch (request) {
    case HIDIOCGRAWINFO:
        *va_arg(args, hidraw_devinfo*) = {BUS_USB, 0x3554, static_cast<int16_t>(0xF517)};
        break;
    case HIDIOCGRDESCSIZE:
        *va_arg(args, int*) = static_cast<int>(descriptor.size());
        break;
    case HIDIOCGRDESC: {
        auto* report = va_arg(args, hidraw_report_descriptor*);
        assert(report->size == descriptor.size());
        std::memcpy(report->value, descriptor.data(), descriptor.size());
        break;
    }
    default:
        errno = ENOTTY;
        result = -1;
    }
    va_end(args);
    return result;
}

int main() {
    test_reports();
    test_reopened_device();
}
