#pragma once
// Non-blocking profile I/O. Crypto and filesystem work never run during ImGui drawing.
#include "profile_store.hpp"
#include <atomic>
#include <thread>
#include <string>
#include <utility>
#include <sys/stat.h>
#include <unistd.h>

namespace ui::profile_async {
enum class Action { Save, Load, Edit, Delete };
struct Result {
    Action action = Action::Save;
    std::string name;
    bool ok = false;
    profile_store::Document loaded;
};
inline std::thread worker;
inline std::atomic<bool> working{false};
inline std::atomic<bool> finished{false};
inline Result result;
inline bool busy() { return working.load(std::memory_order_acquire); }
inline bool submit(Action action, const std::string& name) {
    if (busy() || !profile_store::valid_name(name)) return false;
    if (worker.joinable()) worker.join(); // the old job has already finished
    finished.store(false, std::memory_order_relaxed);
    profile_store::Document snapshot;
    if (action == Action::Save || action == Action::Edit)
        snapshot = profile_store::snapshot(name); // capture live options on UI thread
    working.store(true, std::memory_order_release);
    worker = std::thread([action, name, snapshot = std::move(snapshot)]() mutable {
        Result next;
        next.action = action;
        next.name = name;
        switch (action) {
            case Action::Save:
                next.ok = profile_store::save_encrypted(name, snapshot, false);
                break;
            case Action::Edit: {
                profile_store::Document old;
                next.ok = profile_store::load_document(name, old) &&
                          profile_store::save_encrypted(name, snapshot, true);
                break;
            }
            case Action::Load:
                next.ok = profile_store::load_document(name, next.loaded);
                break;
            case Action::Delete: {
                const std::string path = profile_store::file_path(name);
                struct stat st{};
                next.ok = !path.empty() && ::lstat(path.c_str(), &st) == 0 &&
                          S_ISREG(st.st_mode) && ::unlink(path.c_str()) == 0;
                break;
            }
        }
        result = std::move(next);
        finished.store(true, std::memory_order_release);
    });
    return true;
}
inline bool take(Result& out) {
    if (!finished.load(std::memory_order_acquire)) return false;
    if (worker.joinable()) worker.join();
    out = std::move(result);
    finished.store(false, std::memory_order_release);
    working.store(false, std::memory_order_release);
    return true;
}
inline void shutdown() {
    if (worker.joinable()) worker.join();
    working.store(false, std::memory_order_release);
    finished.store(false, std::memory_order_release);
}
}
