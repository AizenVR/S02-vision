#pragma once
// Opt-in, bounded, asynchronous writer for the embedded WeaponPart RecoilState
// point fields. Uses actual Memory Engine V2 read/write, NOT simulated values.
// A confirmed write is not proof of an accepted multiplayer shot.
#include "silent_write_policy.hpp"
#include "recoil_writer_interlock.hpp"
#include "../game/game.hpp"
#include "../other/memory.hpp"
#include "../other/diag.hpp"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <thread>

namespace silent_recoil_writer {
enum class Status : uint8_t {
    Disabled, Waiting, WeaponMissing, InvalidLayout, Conflict,
    Written, WriteFailed, RestoreUnconfirmed, Stale, RecoilConflict, LeaseWaiting
};
inline const char* description(Status s) noexcept {
    switch (s) {
    case Status::Disabled: return "Off";
    case Status::Waiting: return "Waiting for live target";
    case Status::WeaponMissing: return "WeaponPart not available";
    case Status::InvalidLayout: return "Recoil layout/values rejected";
    case Status::Conflict: return "Game changed recoil fields; writes stopped";
    case Status::Written: return "Recoil field write verified; hit effect unknown";
    case Status::WriteFailed: return "Read/write verification failed";
    case Status::RestoreUnconfirmed: return "Restore unconfirmed; restart session";
    case Status::Stale: return "Stale or changed session";
    case Status::RecoilConflict: return "No Recoil has priority; writer suspended";
    case Status::LeaseWaiting: return "Waiting for previous recoil writer to release";
    }
    return "Unknown";
}
struct Job {
    bool enabled = false;
    bool no_recoil = false;
    int pid = -1;
    uint64_t lib = 0;
    uint64_t epoch = 0;
    uint64_t local = 0;
    uint32_t local_id = 0;
    uint32_t target_id = 0;
    long long sampled_ms = 0;
    silent_angles::Delta angular{};
};
class Writer {
    struct Binding {
        int pid = -1;
        uint64_t lib = 0, epoch = 0, local = 0, part = 0, weapon = 0;
        uint64_t part_class = 0, weapon_class = 0;
        uint32_t local_id = 0, target_id = 0;
        memv2::WriteReceipt receipt{};
    } bound_;
    std::mutex mu_;
    std::condition_variable cv_;
    std::thread worker_;
    Job next_{};
    bool terminate_ = false;
    bool active_ = false;
    std::atomic<Status> status_{Status::Disabled};
    long long last_write_ms_ = 0;
    long long next_discovery_ms_ = 0;
    uint64_t blocked_epoch_ = 0;  // Do not retry uncertain writes in one process epoch.
    Status blocked_status_ = Status::RestoreUnconfirmed;

    static bool read(uint64_t p, uint64_t& value) {
        return bool(memv2::engine().read_value(p, value));
    }
    static bool valid_obj(uint64_t p) { return p > 0x10000ULL && p < 0x0000FFFFFFFFFFFFULL; }
    void publish(Status s) {
        auto before = status_.exchange(s, std::memory_order_relaxed);
        if (before != s) diag::log("SILENT", "writer=%s", description(s));
    }
    bool matches_session(const Job& job) const {
        auto& e = memv2::engine();
        return job.pid > 0 && job.lib && job.epoch && job.epoch == e.epoch() &&
               job.pid == e.pid() && job.lib == e.base();
    }
    bool validate(const Binding& b) const {
        auto& e = memv2::engine();
        if (b.pid != e.pid() || b.lib != e.base() || b.epoch != e.epoch() ||
            !valid_obj(b.local) || !valid_obj(b.part) || !valid_obj(b.weapon)) return false;
        uint64_t actual_part_class{}, actual_weapon_class{}, actual_weapon{};
        uint32_t id = 0;
        return bool(e.read_value(b.local + v100::net_object_id, id)) && id == b.local_id &&
               bool(read(b.part, actual_part_class)) && actual_part_class == b.part_class &&
               bool(read(b.weapon, actual_weapon_class)) && actual_weapon_class == b.weapon_class &&
               bool(read(b.part + v100::nrk_active_weapon, actual_weapon)) && actual_weapon == b.weapon;
    }
    void release() {
        const uint64_t previous_epoch = bound_.epoch;
        const bool held = bound_.receipt.active;
        bool restored = !held;
        if (held && validate(bound_)) {
            auto r = memv2::engine().restore_change(bound_.receipt);
            restored = bool(r);
            // A game-owned update is not overwritten by a stale receipt.
            if (r.error == memv2::Error::Mismatch) {
                silent_write_policy::PunchPair old{};
                const auto a = bound_.receipt.address;
                if (memv2::engine().read_value(a, old) &&
                    bound_.receipt.original.size() == sizeof old &&
                    std::memcmp(&old, bound_.receipt.original.data(), sizeof old) == 0) restored = true;
            }
        }
        recoil_writer_interlock::instance().release(
            recoil_writer_interlock::Owner::SilentAim, bound_.epoch, bound_.weapon);
        bound_ = {};
        last_write_ms_ = 0;
        if (!restored) {
            // Stale receipts from a former PID must not poison a new epoch.
            if (previous_epoch == memv2::engine().epoch()) {
                blocked_epoch_ = previous_epoch;
                blocked_status_ = Status::RestoreUnconfirmed;
            }
            publish(previous_epoch == memv2::engine().epoch()
                    ? Status::RestoreUnconfirmed : Status::Stale);
        }
    }
    bool discover(const Job& job) {
        if (diag::now_ms() < next_discovery_ms_) return false;
        auto& e = memv2::engine();
        if (!matches_session(job) || !valid_obj(job.local) || !job.local_id) return false;
        uint32_t id = 0;
        if (!e.read_value(job.local + v100::net_object_id, id) || id != job.local_id) return false;
        // Resolve classes against the request's PID/lib snapshot, never the
        // potentially changing proc::lib global on this worker thread.
        uint64_t part_class = 0, weapon_class = 0;
        const bool part_ok = read(job.lib + v100::weapon_part_typeinfo, part_class) &&
            typeinfo_guard::resolved_class(part_class);
        const bool weapon_ok = read(job.lib + v100::weapon_instance_typeinfo, weapon_class) &&
            typeinfo_guard::resolved_class(weapon_class);
        if (!part_ok || !weapon_ok) { next_discovery_ms_ = diag::now_ms() + 500; return false; }
        if (!part_class || !weapon_class) { next_discovery_ms_ = diag::now_ms() + 500; return false; }
        uint64_t container{}, list{}, array{}, length{};
        int count = 0;
        if (!e.read_value(job.local + v100::player_parts, container) || !valid_obj(container) ||
            !e.read_value(container + v100::parts_list, list) || !valid_obj(list) ||
            !e.read_value(list + v100::list_count, count) || count <= 0 || count > 64 ||
            !e.read_value(list + v100::list_items, array) || !valid_obj(array) ||
            !e.read_value(array + v100::array_length, length) || length < uint64_t(count) || length > 256) {
            next_discovery_ms_ = diag::now_ms() + 500;
            return false;
        }
        // This scan never runs on the render thread and is limited to 64 parts.
        for (int i = 0; i < count && matches_session(job); ++i) {
            uint64_t part{}, cls{}, weapon{}, wcls{};
            if (!e.read_value(array + v100::array_data + uint64_t(i) * 8, part) || !valid_obj(part) ||
                !read(part, cls) || cls != part_class ||
                !e.read_value(part + v100::nrk_active_weapon, weapon) || !valid_obj(weapon) ||
                !read(weapon, wcls) || wcls != weapon_class) continue;
            bound_ = {job.pid, job.lib, job.epoch, job.local, part, weapon,
                      part_class, weapon_class, job.local_id, job.target_id, {}};
            next_discovery_ms_ = 0;
            return true;
        }
        next_discovery_ms_ = diag::now_ms() + 500;
        return false;
    }
    void apply(const Job& job) {
        auto& gate = recoil_writer_interlock::instance();
        if (!gate.permitted(recoil_writer_interlock::Owner::SilentAim)) {
            if (bound_.part) release();
            if (blocked_epoch_ == memv2::engine().epoch()) return;
            publish(gate.requested() == recoil_writer_interlock::Owner::NoRecoil
                    ? Status::RecoilConflict : Status::Disabled);
            return;
        }
        if (!job.enabled || !job.target_id) {
            if (bound_.part) release();
            if (blocked_epoch_ != memv2::engine().epoch()) blocked_epoch_ = 0;
            if (blocked_epoch_) publish(blocked_status_);
            else publish(job.enabled ? Status::Waiting : Status::Disabled);
            return;
        }
        if (blocked_epoch_ && blocked_epoch_ == memv2::engine().epoch()) {
            publish(blocked_status_); return;
        }
        if (blocked_epoch_ != memv2::engine().epoch()) blocked_epoch_ = 0;
        if (!matches_session(job) || diag::now_ms() < job.sampled_ms ||
            diag::now_ms() - job.sampled_ms > silent_write_policy::kMaxJobAgeMs) {
            if (bound_.part) release();
            if (blocked_epoch_ == memv2::engine().epoch()) return;
            publish(Status::Stale);
            return;
        }
        if (job.no_recoil) {
            if (bound_.part) release();
            if (blocked_epoch_ == memv2::engine().epoch()) return;
            publish(Status::RecoilConflict);
            return;
        }
        if (bound_.pid && (bound_.pid != job.pid || bound_.local != job.local ||
            bound_.local_id != job.local_id || bound_.target_id != job.target_id ||
            bound_.epoch != job.epoch || !validate(bound_))) {
            release();
            if (blocked_epoch_ == memv2::engine().epoch()) return;
        }
        if (!bound_.part && !discover(job)) {
            publish(Status::WeaponMissing);
            return;
        }
        if (!gate.acquire(recoil_writer_interlock::Owner::SilentAim,
                          bound_.epoch, bound_.weapon)) {
            publish(Status::LeaseWaiting);
            return;
        }
        const long long now = diag::now_ms();
        if (last_write_ms_ && now - last_write_ms_ < silent_write_policy::kMinimumWriteIntervalMs) {
            if (!bound_.receipt.active) gate.release(recoil_writer_interlock::Owner::SilentAim,
                                                     bound_.epoch, bound_.weapon);
            return;
        }
        last_write_ms_ = now;
        float multiplier = 0.f;
        const uint64_t a = bound_.part + astra::offsets::field::nrk::kRecoilContext;
        if (!memv2::engine().read_value(a, multiplier)) {
            if (bound_.receipt.active) release();
            else gate.release(recoil_writer_interlock::Owner::SilentAim, bound_.epoch, bound_.weapon);
            if (blocked_epoch_ != memv2::engine().epoch()) publish(Status::InvalidLayout);
            return;
        }
        silent_write_policy::PunchPair wanted{};
        if (!silent_write_policy::make_pair(job.angular, multiplier, wanted)) {
            if (bound_.receipt.active) release();
            else gate.release(recoil_writer_interlock::Owner::SilentAim, bound_.epoch, bound_.weapon);
            if (blocked_epoch_ != memv2::engine().epoch()) publish(Status::InvalidLayout);
            return;
        }
        const uint64_t address = bound_.part + astra::offsets::field::nrk::kRecoilState +
            offsetof(recoil110::RecoilState, previous_actual_point);
        silent_write_policy::PunchPair before{};
        auto& engine = memv2::engine();
        if (!engine.read_value(address, before) || !silent_write_policy::plausible(before)) {
            if (bound_.receipt.active) release();
            else gate.release(recoil_writer_interlock::Owner::SilentAim, bound_.epoch, bound_.weapon);
            if (blocked_epoch_ != engine.epoch()) publish(Status::InvalidLayout);
            return;
        }
        if (!validate(bound_) || !gate.permitted(recoil_writer_interlock::Owner::SilentAim)) {
            release();
            if (blocked_epoch_ != engine.epoch()) publish(Status::Stale);
            return;
        }
        if (!bound_.receipt.active) {
            if (std::memcmp(&before, &wanted, sizeof wanted) == 0) {
                gate.release(recoil_writer_interlock::Owner::SilentAim, bound_.epoch, bound_.weapon);
                publish(Status::Waiting); return;
            }
            auto r = engine.apply_change(address, &before, &wanted, sizeof wanted, bound_.receipt);
            if (!r) gate.release(recoil_writer_interlock::Owner::SilentAim, bound_.epoch, bound_.weapon);
            publish(r ? Status::Written : Status::WriteFailed);
            return;
        }
        if (bound_.receipt.applied.size() != sizeof before ||
            std::memcmp(&before, bound_.receipt.applied.data(), sizeof before) != 0) {
            // Another system wrote a value. Do not overwrite it or restore an old value.
            bound_.receipt = {};
            gate.release(recoil_writer_interlock::Owner::SilentAim, bound_.epoch, bound_.weapon);
            blocked_epoch_ = engine.epoch();
            blocked_status_ = Status::Conflict;
            publish(Status::Conflict);
            return;
        }
        if (std::memcmp(&before, &wanted, sizeof wanted) == 0) return;
        const auto r = engine.write_verified(address, &before, &wanted, sizeof wanted);
        if (r) {
            bound_.receipt.applied.assign(reinterpret_cast<const uint8_t*>(&wanted),
                reinterpret_cast<const uint8_t*>(&wanted) + sizeof wanted);
            publish(Status::Written);
        } else {
            release();
            if (blocked_epoch_ != engine.epoch()) publish(Status::WriteFailed);
        }
    }
    void loop() {
        for (;;) {
            Job job{};
            {
                std::unique_lock<std::mutex> lock(mu_);
                cv_.wait_for(lock, std::chrono::milliseconds(85), [&] { return active_ || terminate_; });
                if (terminate_) break;
                job = next_;
                active_ = false;
            }
            apply(job);
        }
        if (bound_.part) release();
    }
public:
    Writer() = default;
    Writer(const Writer&) = delete;
    Writer& operator=(const Writer&) = delete;
    ~Writer() {
        {
            std::lock_guard<std::mutex> lock(mu_);
            terminate_ = true;
        }
        cv_.notify_one();
        if (worker_.joinable()) worker_.join();
    }
    void submit(Job job) {
        {
            std::lock_guard<std::mutex> lock(mu_);
            next_ = job; active_ = true;
            if (!worker_.joinable()) worker_ = std::thread([this] { loop(); });
        }
        cv_.notify_one();
    }
    void stop() {
        if (worker_.joinable()) submit({});
        else status_.store(Status::Disabled);
    }
    // Only called at process teardown, before Memory Engine is shut down.
    void shutdown() {
        {
            std::lock_guard<std::mutex> lock(mu_);
            terminate_ = true;
        }
        cv_.notify_one();
        if (worker_.joinable()) worker_.join();
    }
    Status current_status() const { return status_.load(std::memory_order_relaxed); }
};
inline Writer& engine() { static Writer instance; return instance; }
} // namespace silent_recoil_writer
