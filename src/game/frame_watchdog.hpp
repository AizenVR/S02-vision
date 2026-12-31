#pragma once
#include <atomic>
#include <cstdint>

// Passive monitoring: the watchdog never touches GL or game memory.
namespace frame_watchdog {
enum class Stage : unsigned char {
    Idle, Session, DrawBegin, Menu, LibCheck, Esp, Combat, Exploits,
    Preview, DrawEnd
};
inline const char* name(Stage stage) {
    switch (stage) {
    case Stage::Idle: return "idle";
    case Stage::Session: return "session";
    case Stage::DrawBegin: return "draw-begin";
    case Stage::Menu: return "menu";
    case Stage::LibCheck: return "lib-check";
    case Stage::Esp: return "esp";
    case Stage::Combat: return "combat";
    case Stage::Exploits: return "exploits";
    case Stage::Preview: return "preview";
    case Stage::DrawEnd: return "draw-end";
    }
    return "unknown";
}
struct Snapshot { Stage stage; long long elapsed_ms; };
struct Monitor {
    std::atomic<Stage> stage{Stage::Idle};
    std::atomic<long long> entered_ms{0};
    void enter(Stage next, long long now) {
        stage.store(Stage::Idle, std::memory_order_relaxed);
        entered_ms.store(now, std::memory_order_relaxed);
        stage.store(next, std::memory_order_release);
    }
    void finish() { stage.store(Stage::Idle, std::memory_order_release); }
    Snapshot inspect(long long now) const {
        const Stage current = stage.load(std::memory_order_acquire);
        if (current == Stage::Idle) return {current, 0};
        const long long since = entered_ms.load(std::memory_order_relaxed);
        return {current, since > 0 && now > since ? now - since : 0};
    }
};
} // namespace frame_watchdog
