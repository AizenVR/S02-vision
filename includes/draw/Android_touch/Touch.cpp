// Android touch bridge: reader threads own no ImGui state. Events are applied
// exclusively by the EGL/render thread before ImGui::NewFrame().

#include <atomic>
#include <cfloat>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <poll.h>
#include <thread>
#include <vector>
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include "imgui.h"
#include "Android_touch/Touch.hpp"
#include "Android_touch/touch_event_queue.hpp"

namespace touch {
namespace {
constexpr int kPollTimeoutMs = 100;

struct Device {
    int fd = -1;
    bool tracking_id = false;
    input_absinfo abs_x{}, abs_y{};
    float x_multiplier = 0.0f, y_multiplier = 0.0f;

    explicit Device(const char* path, int32_t screen_w, int32_t screen_h) {
        fd = ::open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) return;
        if (::ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &abs_x) < 0 ||
            ::ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &abs_y) < 0 ||
            abs_x.maximum <= 0 || abs_y.maximum <= 0) {
            close();
            return;
        }
        input_absinfo tracking{};
        tracking_id = ::ioctl(fd, EVIOCGABS(ABS_MT_TRACKING_ID), &tracking) == 0 &&
                      tracking.minimum <= 0 && tracking.maximum > 0;
        resize(screen_w, screen_h);
    }

    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;
    ~Device() { close(); }

    void close() {
        if (fd >= 0) { ::close(fd); fd = -1; }
    }

    void resize(int32_t screen_w, int32_t screen_h) {
        const float big = std::fmax(float(abs_x.maximum), float(abs_y.maximum));
        const float small = std::fmin(float(abs_x.maximum), float(abs_y.maximum));
        if (screen_w <= 0 || screen_h <= 0 || big <= 0 || small <= 0) return;
        x_multiplier = float(screen_w) / (screen_w > screen_h ? big : small);
        y_multiplier = float(screen_h) / (screen_w > screen_h ? small : big);
    }
};

std::atomic<bool> running{false};
uint8_t orientation = 0;             // Render thread only.
std::vector<std::unique_ptr<Device>> devices;
std::vector<std::thread> readers;
EventQueue pending_events;

void read_device(const Device* device, std::size_t index) {
    // The FD stays open until all reader threads have joined.
    bool down = false;
    bool saw_button_touch = false;
    float x = 0.0f, y = 0.0f;
    input_event events[64]{};
    while (running.load(std::memory_order_acquire)) {
        pollfd item{device->fd, POLLIN, 0};
        const int polled = ::poll(&item, 1, kPollTimeoutMs);
        if (polled < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (polled == 0) continue;
        if (item.revents & (POLLERR | POLLHUP | POLLNVAL)) break;
        if (!(item.revents & POLLIN)) continue;
        const ssize_t n = ::read(device->fd, events, sizeof(events));
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) continue;
            break;
        }
        if (n == 0) break;
        const ssize_t count = n / ssize_t(sizeof(input_event));
        for (ssize_t i = 0; i < count; ++i) {
            const auto& event = events[i];
            if (event.type == EV_ABS) {
                if (device->tracking_id && event.code == ABS_MT_TRACKING_ID)
                    down = event.value != -1;
                else if (event.code == ABS_MT_POSITION_X) x = float(event.value);
                else if (event.code == ABS_MT_POSITION_Y) y = float(event.value);
            } else if (!device->tracking_id && event.type == EV_KEY && event.code == BTN_TOUCH) {
                saw_button_touch = true;
                down = event.value != 0;
            } else if (event.type == EV_SYN && event.code == SYN_REPORT) {
                // Compatibility with simple devices that provide neither
                // tracking IDs nor BTN_TOUCH (the legacy backend's fallback).
                if (!device->tracking_id && !saw_button_touch) down = count > 2;
                pending_events.push({index, x, y, down});
            }
        }
    }
    if (down) pending_events.push({index, x, y, false});
}
} // namespace

bool init(int32_t screen_w, int32_t screen_h, uint8_t new_orientation) {
    shutdown();
    orientation = new_orientation;
    DIR* dir = ::opendir("/dev/input");
    if (!dir) return false;
    while (dirent* entry = ::readdir(dir)) {
        if (std::strncmp(entry->d_name, "event", 5) != 0) continue;
        char path[128];
        const int len = std::snprintf(path, sizeof(path), "/dev/input/%s", entry->d_name);
        if (len <= 0 || len >= int(sizeof(path))) continue;
        auto device = std::make_unique<Device>(path, screen_w, screen_h);
        if (device->fd >= 0) devices.push_back(std::move(device));
    }
    ::closedir(dir);
    if (devices.empty()) return false;
    running.store(true, std::memory_order_release);
    for (std::size_t i = 0; i < devices.size(); ++i)
        readers.emplace_back(read_device, devices[i].get(), i);
    return true;
}

void update(int32_t screen_w, int32_t screen_h, uint8_t new_orientation) {
    orientation = new_orientation;
    for (auto& device : devices) device->resize(screen_w, screen_h);
}

void updateOrientation(uint8_t new_orientation) { orientation = new_orientation; }

void pump() {
    if (devices.empty()) return;
    ImGuiIO& io = ImGui::GetIO();
    for (const auto& event : pending_events.drain()) {
        if (event.device >= devices.size()) continue;
        const Device& device = *devices[event.device];
        float x = event.x, y = event.y;
        switch (orientation) {
            case 1: x = event.y; y = device.abs_x.maximum - event.x; break;
            case 2: x = device.abs_x.maximum - event.x;
                    y = device.abs_y.maximum - event.y; break;
            case 3: x = device.abs_y.maximum - event.y; y = event.x; break;
            default: break;
        }
        if (event.down) io.AddMousePosEvent(x * device.x_multiplier, y * device.y_multiplier);
        io.AddMouseButtonEvent(0, event.down);
    }
}

void reset_interaction() {
    // Android keyboards/dialogs can interrupt a finger sequence without
    // delivering its final SYN_REPORT to this device. Never replay the old
    // down event when gameplay focus returns: the ImGui widget would stay held.
    // Render-thread only: use the same thread that pumps ImGui input.
    pending_events.clear();
    ImGuiIO& io = ImGui::GetIO();
    io.AddMouseButtonEvent(0, false);
    io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
}

void shutdown() {
    running.store(false, std::memory_order_release);
    for (auto& reader : readers) if (reader.joinable()) reader.join();
    readers.clear();
    devices.clear();
    pending_events.clear();
}

} // namespace touch
