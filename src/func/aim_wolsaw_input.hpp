#pragma once
// Wolsaw's multitouch event backend, adapted for AL's landscape overlay.
// This only submits Linux input events; it does not change game memory.
// Never reuse an occupied MT slot or release a finger that belongs to the user.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <chrono>
#include "aim_touch_schedule.hpp"

namespace aim_wolsaw_input {
inline constexpr unsigned kMaxSlots = 64;
inline constexpr int kDragSteps = 3;
inline constexpr int kStepDelayMs = 9;
inline constexpr int kTrackingIdMin = 8192;

struct Point { int x{}, y{}; };
struct Axis { int low{}, high{}; };

inline bool valid_axis(Axis a) noexcept {
    return a.high > a.low && a.high - a.low <= 1000000;
}

// Rotation is the input-device orientation (0,1,2,3), not the overlay ABI.
// A portrait touch sensor paired with a landscape surface implies 90-degree
// input rotation on devices which continue reporting display rotation zero.
inline int effective_rotation(int rotation, float width, float height,
                              Axis x, Axis y) noexcept {
    if (rotation < 0 || rotation > 3 || !valid_axis(x) || !valid_axis(y)) return -1;
    if (width > height && (x.high - x.low) < (y.high - y.low) && rotation == 0)
        return 1;
    if (width > height && (x.high - x.low) > (y.high - y.low) && rotation == 1)
        return 0;
    return rotation;
}

inline bool map_point(float px, float py, float width, float height,
                      int rotation, Axis x, Axis y, Point& out) noexcept {
    if (!(width >= 320.f && height >= 240.f) ||
        !std::isfinite(px) || !std::isfinite(py) || !std::isfinite(width) ||
        !std::isfinite(height) || !valid_axis(x) || !valid_axis(y) ||
        rotation < 0 || rotation > 3) return false;
    const float sx = std::clamp(px / width, 0.f, 1.f);
    const float sy = std::clamp(py / height, 0.f, 1.f);
    float rx = sx, ry = sy;
    switch (rotation) {
        case 1: rx = 1.f - sy; ry = sx; break;
        case 2: rx = 1.f - sx; ry = 1.f - sy; break;
        case 3: rx = sy; ry = 1.f - sx; break;
        default: break;
    }
    out.x = std::clamp(x.low + int(std::lround(rx * float(x.high - x.low))), x.low, x.high);
    out.y = std::clamp(y.low + int(std::lround(ry * float(y.high - y.low))), y.low, y.high);
    return true;
}

inline constexpr unsigned kBitsPerWord = 8 * sizeof(unsigned long);
template <unsigned N>
inline bool bit(const unsigned long (&bits)[N], unsigned index) noexcept {
    return index / kBitsPerWord < N &&
        (bits[index / kBitsPerWord] & (1UL << (index % kBitsPerWord))) != 0;
}

class TouchDevice final {
    int fd_ = -1;
    Axis x_{}, y_{};
    int min_slot_ = 0, max_slot_ = 0;
    int tracking_min_ = 0, tracking_max_ = 65535;
    int rotation_ = -1;
    int active_slot_ = -1;
    Point begin_{}, end_{};
    int step_ = 0;
    long long started_ms_ = 0;
public:
    enum class Progress { Idle, Moving, Finished, Failed };
    TouchDevice() = default;
    TouchDevice(const TouchDevice&) = delete;
    TouchDevice& operator=(const TouchDevice&) = delete;
    ~TouchDevice() { close(); }
    bool ready() const noexcept { return fd_ >= 0; }
    bool active() const noexcept { return active_slot_ >= 0; }
    int rotation() const noexcept { return rotation_; }
    void close() noexcept {
        if (active()) cancel();
        if (fd_ >= 0) { ::close(fd_); fd_ = -1; }
    }

    bool open() noexcept {
        if (ready()) return true;
        DIR* directory = ::opendir("/dev/input");
        if (!directory) return false;
        for (dirent* item = ::readdir(directory); item; item = ::readdir(directory)) {
            if (std::strncmp(item->d_name, "event", 5) != 0 || !item->d_name[5]) continue;
            bool decimal = true;
            for (const char* p = item->d_name + 5; *p; ++p)
                if (*p < '0' || *p > '9') decimal = false;
            if (!decimal) continue;
            char path[80]{};
            std::snprintf(path, sizeof(path), "/dev/input/%s", item->d_name);
            int fd = ::open(path, O_RDWR | O_CLOEXEC);
            if (fd < 0) continue;
            unsigned long types[(EV_MAX + kBitsPerWord) / kBitsPerWord]{};
            unsigned long axes[(ABS_MAX + kBitsPerWord) / kBitsPerWord]{};
            input_absinfo xi{}, yi{}, slot{}, tracking{};
            const bool compatible =
                ::ioctl(fd, EVIOCGBIT(0, sizeof(types)), types) >= 0 &&
                bit(types, EV_ABS) &&
                ::ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(axes)), axes) >= 0 &&
                bit(axes, ABS_MT_SLOT) && bit(axes, ABS_MT_TRACKING_ID) &&
                bit(axes, ABS_MT_POSITION_X) && bit(axes, ABS_MT_POSITION_Y) &&
                ::ioctl(fd, EVIOCGABS(ABS_MT_SLOT), &slot) >= 0 &&
                ::ioctl(fd, EVIOCGABS(ABS_MT_TRACKING_ID), &tracking) >= 0 &&
                ::ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &xi) >= 0 &&
                ::ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &yi) >= 0 &&
                slot.minimum == 0 && slot.maximum >= 1 && slot.maximum < int(kMaxSlots) &&
                tracking.maximum > tracking.minimum &&
                valid_axis({xi.minimum, xi.maximum}) &&
                valid_axis({yi.minimum, yi.maximum});
            int32_t states[kMaxSlots + 1]{};
            states[0] = ABS_MT_TRACKING_ID;
            const int slot_count = compatible ? slot.maximum + 1 : 0;
            const bool slots_readable = compatible &&
                ::ioctl(fd, EVIOCGMTSLOTS((slot_count + 1) * sizeof(int32_t)), states) >= 0;
            if (slots_readable) {
                fd_ = fd;
                x_ = {xi.minimum, xi.maximum};
                y_ = {yi.minimum, yi.maximum};
                min_slot_ = slot.minimum;
                max_slot_ = slot.maximum;
                tracking_min_ = tracking.minimum;
                tracking_max_ = tracking.maximum;
                break;
            }
            ::close(fd);
        }
        ::closedir(directory);
        return ready();
    }

    // Non-blocking gesture: main/render thread advances it on later frames.
    // No additional thread is allowed to outlive the game session or ImGui.
    bool begin_swipe(float screen_width, float screen_height, int orientation,
                     int x0, int y0, int x1, int y1,
                     long long now_ms) noexcept {
        if (!ready() || active() || now_ms <= 0 ||
            !std::isfinite(screen_width) || !std::isfinite(screen_height)) return false;
        const int rotation = effective_rotation(orientation, screen_width, screen_height, x_, y_);
        if (rotation < 0) return false;
        Point begin{}, end{};
        if (!map_point(float(x0), float(y0), screen_width, screen_height,
                       rotation, x_, y_, begin) ||
            !map_point(float(x1), float(y1), screen_width, screen_height,
                       rotation, x_, y_, end) ||
            (begin.x == end.x && begin.y == end.y)) return false;
        int slot = -1;
        bool other_fingers = false;
        if (!select_free_slot(slot, other_fingers)) return false;
        const int base_id = tracking_max_ > kTrackingIdMin + 1 ?
            std::max(kTrackingIdMin, tracking_min_) : std::max(0, tracking_min_);
        const int span = tracking_max_ - base_id;
        if (span < 1) return false;
        const int tracking = base_id + 1 +
            int(std::chrono::steady_clock::now().time_since_epoch().count() % span);
        active_slot_ = slot;
        begin_ = begin;
        end_ = end;
        started_ms_ = now_ms;
        step_ = 0;
        rotation_ = rotation;
        const bool sent = send(EV_ABS, ABS_MT_SLOT, slot) &&
                          send(EV_ABS, ABS_MT_TRACKING_ID, tracking) &&
                          send(EV_ABS, ABS_MT_POSITION_X, begin.x) &&
                          send(EV_ABS, ABS_MT_POSITION_Y, begin.y) &&
                          send(EV_KEY, BTN_TOUCH, 1) &&
                          send(EV_SYN, SYN_REPORT, 0);
        if (!sent) { close(); return false; }
        (void)other_fingers;
        return true;
    }

    Progress advance(long long now_ms) noexcept {
        if (!active()) return Progress::Idle;
        const long long age = now_ms - started_ms_;
        const auto action = aim_touch_schedule::next(step_, age,
            kDragSteps, kStepDelayMs, 300);
        if (action == aim_touch_schedule::Action::Abort) {
            close();
            return Progress::Failed;
        }
        if (action == aim_touch_schedule::Action::Move) {
            // Advance no more than one point per frame. Android receives
            // the movement in separate SYN_REPORT packets.
            ++step_;
            const int x = begin_.x + (end_.x - begin_.x) * step_ / kDragSteps;
            const int y = begin_.y + (end_.y - begin_.y) * step_ / kDragSteps;
            if (!send(EV_ABS, ABS_MT_SLOT, active_slot_) ||
                !send(EV_ABS, ABS_MT_POSITION_X, x) ||
                !send(EV_ABS, ABS_MT_POSITION_Y, y) ||
                !send(EV_SYN, SYN_REPORT, 0)) {
                close();
                return Progress::Failed;
            }
        } else if (action == aim_touch_schedule::Action::Release) {
            const bool released = release_contact();
            if (!released) close();
            return released ? Progress::Finished : Progress::Failed;
        }
        return Progress::Moving;
    }

    // Always releases only the slot allocated by this adapter.
    void cancel() noexcept {
        if (active() && !release_contact() && fd_ >= 0) {
            ::close(fd_);
            fd_ = -1;
        }
    }

private:
    bool release_contact() noexcept {
        if (!active()) return true;
        const int slot = active_slot_;
        active_slot_ = -1;
        step_ = 0;
        started_ms_ = 0;
        if (fd_ < 0) return false;
        bool released = send(EV_ABS, ABS_MT_SLOT, slot) &&
                        send(EV_ABS, ABS_MT_TRACKING_ID, -1) &&
                        send(EV_SYN, SYN_REPORT, 0);
        int unused = -1;
        bool still_down = false;
        if (released && select_free_slot(unused, still_down) && !still_down)
            released = send(EV_KEY, BTN_TOUCH, 0) &&
                       send(EV_SYN, SYN_REPORT, 0);
        return released;
    }

    bool send(unsigned short type, unsigned short code, int value) noexcept {
        input_event ev{};
        ev.type = type; ev.code = code; ev.value = value;
        return ::write(fd_, &ev, sizeof(ev)) == ssize_t(sizeof(ev));
    }
    bool select_free_slot(int& free_slot, bool& any_fingers) noexcept {
        // EVIOCGMTSLOTS returns [ABS_MT_TRACKING_ID, slot0, slot1, ...].
        int32_t data[kMaxSlots + 1]{};
        data[0] = ABS_MT_TRACKING_ID;
        const int count = max_slot_ - min_slot_ + 1;
        if (count < 2 || count > int(kMaxSlots) ||
            ::ioctl(fd_, EVIOCGMTSLOTS((count + 1) * sizeof(int32_t)), data) < 0)
            return false;
        free_slot = -1;
        any_fingers = false;
        for (int i = 0; i < count; ++i) {
            if (data[i + 1] != -1) any_fingers = true;
            else if (free_slot < 0) free_slot = i + min_slot_;
        }
        // Prefer a high free slot; Android usually uses low indices for hands.
        for (int i = count - 1; i >= 1; --i)
            if (data[i + 1] == -1) { free_slot = i + min_slot_; break; }
        return free_slot >= 1;
    }
};
} // namespace aim_wolsaw_input
