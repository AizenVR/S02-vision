#pragma once
// VISION Memory Engine V2. Real backends only: no fabricated values.
// Does not weaken OS permissions. The caller owns access and process identity.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <future>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace memv2 {

using ReadFn = bool (*)(uint64_t, void*, size_t);
using WriteFn = bool (*)(uint64_t, const void*, size_t);
inline uint64_t clock_ms() {
    return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}
inline bool valid_span(uint64_t address, size_t size) {
    return address >= 0x1000 && size > 0 && size <= 8u * 1024u * 1024u &&
        address <= UINT64_MAX - size;
}

enum class Error : uint8_t { Ok, Invalid, Unbound, Backend, Stale, NoAccess, Busy,
                             Cancelled, Mismatch, VerifyFailed, Limit };
inline const char* error_name(Error error) {
    switch (error) {
    case Error::Ok: return "ok";
    case Error::Invalid: return "invalid";
    case Error::Unbound: return "unbound";
    case Error::Backend: return "backend_failure";
    case Error::Stale: return "stale_session";
    case Error::NoAccess: return "no_access";
    case Error::Busy: return "worker_busy";
    case Error::Cancelled: return "cancelled";
    case Error::Mismatch: return "value_changed";
    case Error::VerifyFailed: return "verify_failed";
    case Error::Limit: return "budget_exceeded";
    }
    return "unknown";
}
struct Result {
    Error error = Error::Invalid;
    size_t bytes = 0;
    explicit operator bool() const { return error == Error::Ok; }
};
struct Metrics {
    std::atomic<uint64_t> read_ok{0}, read_fail{0}, write_ok{0}, write_fail{0};
    std::atomic<uint64_t> read_bytes{0}, write_bytes{0};
    std::atomic<uint64_t> sampled_read_us{0}, sampled_write_us{0};
    std::atomic<uint64_t> slow_reads{0}, slow_writes{0};
};
struct MetricsSnapshot {
    uint64_t read_ok = 0, read_fail = 0, write_ok = 0, write_fail = 0;
    uint64_t read_bytes = 0, write_bytes = 0;
    uint64_t slow_reads = 0, slow_writes = 0;
};
struct Region {
    uint64_t begin = 0, end = 0, file_offset = 0;
    bool read = false, write = false, exec = false;
    std::string name;
    bool contains(uint64_t address, size_t size = 1) const {
        return size && address >= begin && address < end &&
            size <= end - address;
    }
};
struct Snapshot {
    uint64_t epoch = 0;
    uint64_t created_ms = 0;
    uint64_t address = 0;
    std::vector<uint8_t> bytes;
};
struct WriteReceipt {
    uint64_t epoch = 0;
    uint64_t address = 0;
    std::vector<uint8_t> original, applied;
    bool active = false;
};
struct ObjectGuard {
    uint64_t epoch = 0;
    uint64_t identity_address = 0;
    std::vector<uint8_t> identity;
};
struct ReadOp {
    uint64_t address = 0;
    void* output = nullptr;
    size_t size = 0;
};
struct Watch {
    Snapshot previous;
    bool initialized = false;
};
struct WatchChange {
    Result result;
    bool changed = false;
    size_t changed_bytes = 0;
};
struct ScanResult {
    Error error = Error::Invalid;
    uint64_t epoch = 0;
    size_t bytes_read = 0;
    std::vector<uint64_t> matches;
};

class Engine {
public:
    explicit Engine(ReadFn read, WriteFn write) : read_(read), write_(write) {}
    ~Engine() { shutdown(); }
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    void bind(int pid, uint64_t base) {
        if (pid_.load(std::memory_order_relaxed) == pid &&
            base_.load(std::memory_order_relaxed) == base) return;
        std::lock_guard<std::mutex> guard(state_mu_);
        if (pid_.load(std::memory_order_relaxed) == pid &&
            base_.load(std::memory_order_relaxed) == base) return;
        // Epoch increments BEFORE publication, so pending async work expires.
        epoch_.fetch_add(1, std::memory_order_acq_rel);
        pid_.store(pid, std::memory_order_release);
        base_.store(base, std::memory_order_release);
        { std::lock_guard<std::mutex> map_lock(map_mu_); regions_.clear(); map_epoch_ = 0; }
        { std::lock_guard<std::mutex> cache_lock(cache_mu_); cache_.clear(); }
    }
    uint64_t epoch() const { return epoch_.load(std::memory_order_acquire); }
    int pid() const { return pid_.load(std::memory_order_acquire); }
    uint64_t base() const { return base_.load(std::memory_order_acquire); }

    void record_read(bool ok, size_t bytes, uint64_t latency_us = 0) {
        if (ok) { ++metrics_.read_ok; metrics_.read_bytes.fetch_add(bytes, std::memory_order_relaxed); }
        else ++metrics_.read_fail;
        if (latency_us >= 10000) ++metrics_.slow_reads;
    }
    void record_write(bool ok, size_t bytes, uint64_t latency_us = 0) {
        if (ok) { ++metrics_.write_ok; metrics_.write_bytes.fetch_add(bytes, std::memory_order_relaxed); }
        else ++metrics_.write_fail;
        if (latency_us >= 10000) ++metrics_.slow_writes;
        if (ok) invalidate_cache();
    }
    MetricsSnapshot metrics() const {
        MetricsSnapshot m;
        m.read_ok = metrics_.read_ok.load(); m.read_fail = metrics_.read_fail.load();
        m.write_ok = metrics_.write_ok.load(); m.write_fail = metrics_.write_fail.load();
        m.read_bytes = metrics_.read_bytes.load(); m.write_bytes = metrics_.write_bytes.load();
        m.slow_reads = metrics_.slow_reads.load(); m.slow_writes = metrics_.slow_writes.load();
        return m;
    }
    // Detailed methods refuse values from an unbound or replaced process.
    Result read(uint64_t address, void* out, size_t size) const {
        if (!out || !read_ || !valid_span(address, size)) return {Error::Invalid, 0};
        std::memset(out, 0, size);
        const auto token = epoch();
        if (pid() <= 0) return {Error::Unbound, 0};
        if (!read_(address, out, size)) { std::memset(out, 0, size); return {Error::Backend, 0}; }
        if (token != epoch()) { std::memset(out, 0, size); return {Error::Stale, 0}; }
        return {Error::Ok, size};
    }
    Result write(uint64_t address, const void* data, size_t size) {
        if (!data || !write_ || !valid_span(address, size)) return {Error::Invalid, 0};
        const auto token = epoch();
        if (pid() <= 0) return {Error::Unbound, 0};
        if (!write_(address, data, size)) return {Error::Backend, 0};
        invalidate_cache();
        return token == epoch() ? Result{Error::Ok, size} : Result{Error::Stale, 0};
    }
    template <class T> Result read_value(uint64_t a, T& out) const {
        static_assert(std::is_trivially_copyable<T>::value, "POD required");
        T v{};
        const auto r = read(a, &v, sizeof v);
        out = v;
        return r;
    }

    // Explicit TTL cache: never used silently by rpm<T> or ESP reads.
    Result read_cached(uint64_t address, void* out, size_t size, uint32_t ttl_ms = 25) {
        if (!out || !valid_span(address, size) || !ttl_ms) return read(address, out, size);
        const uint64_t now = clock_ms(), token = epoch();
        {
            std::lock_guard<std::mutex> lock(cache_mu_);
            auto it = cache_.find(address);
            if (it != cache_.end() && it->second.epoch == token &&
                it->second.bytes.size() == size && now >= it->second.time &&
                now - it->second.time <= ttl_ms) {
                std::memcpy(out, it->second.bytes.data(), size);
                if (token != epoch()) { std::memset(out, 0, size); return {Error::Stale, 0}; }
                return {Error::Ok, size};
            }
        }
        std::vector<uint8_t> bytes(size);
        const auto r = read(address, bytes.data(), size);
        if (!r) { std::memset(out, 0, size); return r; }
        if (token != epoch()) { std::memset(out, 0, size); return {Error::Stale, 0}; }
        std::memcpy(out, bytes.data(), size);
        {
            std::lock_guard<std::mutex> lock(cache_mu_);
            if (cache_.size() >= 256) cache_.clear(); // deterministic upper bound
            cache_[address] = {token, now, std::move(bytes)};
        }
        return r;
    }
    void invalidate_cache() {
        std::lock_guard<std::mutex> lock(cache_mu_);
        cache_.clear();
    }

    // Caller defines a stable identity (e.g. an ID field or type tag) before
    // trusting an object's cached address. Avoids assuming any Unity layout.
    Result capture_identity(uint64_t address, size_t size, ObjectGuard& guard) const {
        if (size == 0 || size > 64) return {Error::Invalid, 0};
        ObjectGuard next;
        next.epoch = epoch(); next.identity_address = address; next.identity.resize(size);
        auto result = read(address, next.identity.data(), size);
        if (result) guard = std::move(next);
        return result;
    }
    Result validate_identity(const ObjectGuard& guard) const {
        if (guard.epoch != epoch()) return {Error::Stale, 0};
        if (guard.identity.empty() || guard.identity.size() > 64) return {Error::Invalid, 0};
        std::vector<uint8_t> actual(guard.identity.size());
        auto result = read(guard.identity_address, actual.data(), actual.size());
        if (!result) return result;
        return actual == guard.identity ? result : Result{Error::Mismatch, 0};
    }

    // Reads /proc/<pid>/maps for the ACTUAL bound process, not an offline map.
    // An empty map never means a region is safe to access.
    Result refresh_maps() {
        const int current_pid = pid();
        const uint64_t token = epoch();
        if (current_pid <= 0) return {Error::Unbound, 0};
        char path[64];
        std::snprintf(path, sizeof path, "/proc/%d/maps", current_pid);
        FILE* fp = std::fopen(path, "r");
        if (!fp) return {Error::NoAccess, 0};
        std::vector<Region> incoming;
        char line[2048];
        while (incoming.size() < 32768 && std::fgets(line, sizeof line, fp)) {
            unsigned long long start = 0, end = 0, offset = 0;
            char perm[5]{};
            int pos = 0;
            if (std::sscanf(line, "%llx-%llx %4s %llx %*s %*s %n", &start, &end, perm, &offset, &pos) < 4 || end <= start) continue;
            Region region;
            region.begin = start; region.end = end; region.file_offset = offset;
            region.read = perm[0] == 'r'; region.write = perm[1] == 'w'; region.exec = perm[2] == 'x';
            if (pos > 0 && static_cast<size_t>(pos) < sizeof line) {
                region.name = line + pos;
                while (!region.name.empty() && (region.name.back() == '\n' || region.name.back() == '\r')) region.name.pop_back();
            }
            incoming.push_back(std::move(region));
        }
        std::fclose(fp);
        if (token != epoch()) return {Error::Stale, 0};
        std::sort(incoming.begin(), incoming.end(), [](const Region& a, const Region& b) { return a.begin < b.begin; });
        const auto count = incoming.size();
        { std::lock_guard<std::mutex> lock(map_mu_);
          if (token != epoch()) return {Error::Stale, 0};
          regions_ = std::move(incoming); map_epoch_ = token;
        }
        return {Error::Ok, count};
    }
    std::vector<Region> maps() const {
        std::lock_guard<std::mutex> lock(map_mu_);
        return map_epoch_ == epoch() ? regions_ : std::vector<Region>{};
    }
    bool region_allows(uint64_t address, size_t size, bool for_write) const {
        std::lock_guard<std::mutex> lock(map_mu_);
        if (map_epoch_ != epoch() || !valid_span(address, size)) return false;
        auto it = std::upper_bound(regions_.begin(), regions_.end(), address,
            [](uint64_t a, const Region& r) { return a < r.begin; });
        if (it == regions_.begin()) return false;
        --it;
        return it->contains(address, size) && (for_write ? it->write : it->read);
    }

    // Real multi-read scheduler: adjacent spans share one backend read.
    // Each destination is cleared on error. No speculative memory gaps.
    std::vector<Result> read_batch(const std::vector<ReadOp>& operations) const {
        std::vector<Result> statuses(operations.size(), {Error::Invalid, 0});
        if (operations.size() > 512) return statuses;
        std::vector<size_t> order(operations.size());
        for (size_t i = 0; i < operations.size(); ++i) order[i] = i;
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
            return operations[a].address < operations[b].address;
        });
        size_t i = 0;
        while (i < order.size()) {
            const size_t first = order[i];
            const auto& op = operations[first];
            if (!op.output || !valid_span(op.address, op.size)) {
                if (op.output && op.size <= 8u * 1024u * 1024u) std::memset(op.output, 0, op.size);
                ++i; continue;
            }
            uint64_t end = op.address + op.size;
            size_t j = i + 1;
            while (j < order.size()) {
                const auto& next = operations[order[j]];
                if (!next.output || !valid_span(next.address, next.size) ||
                    next.address != end || next.address + next.size - op.address > 128 * 1024) break;
                end += next.size;
                ++j;
            }
            if (j == i + 1) {
                statuses[first] = read(op.address, op.output, op.size);
            } else {
                std::vector<uint8_t> buffer(size_t(end - op.address));
                const auto entire = read(op.address, buffer.data(), buffer.size());
                for (size_t k = i; k < j; ++k) {
                    const auto& part = operations[order[k]];
                    if (entire) {
                        std::memcpy(part.output, buffer.data() + size_t(part.address - op.address), part.size);
                        statuses[order[k]] = {Error::Ok, part.size};
                    } else {
                        // A map boundary may make the combined read fail;
                        // retry each span independently rather than lose data.
                        statuses[order[k]] = read(part.address, part.output, part.size);
                    }
                }
            }
            i = j;
        }
        return statuses;
    }
    // Poll a watch only when requested; no hidden high-rate background traffic.
    WatchChange poll_watch(uint64_t address, size_t size, Watch& watch) const {
        Snapshot current;
        auto r = snapshot(address, size, current);
        if (!r) return {r, false, 0};
        size_t changes = 0;
        if (watch.initialized && watch.previous.address == address &&
            watch.previous.epoch == current.epoch && watch.previous.bytes.size() == current.bytes.size()) {
            for (size_t i = 0; i < current.bytes.size(); ++i)
                changes += current.bytes[i] != watch.previous.bytes[i];
        }
        watch.previous = std::move(current);
        watch.initialized = true;
        return {r, changes != 0, changes};
    }

    Result snapshot(uint64_t address, size_t size, Snapshot& out) const {
        if (!valid_span(address, size) || size > 256 * 1024) return {Error::Limit, 0};
        Snapshot next;
        next.epoch = epoch(); next.address = address;
        next.bytes.resize(size);
        auto r = read(address, next.bytes.data(), size);
        if (!r) return r;
        next.created_ms = clock_ms();
        out = std::move(next);
        return r;
    }
    // Compare snapshots without modifying the target process.
    static std::vector<size_t> differences(const Snapshot& lhs, const Snapshot& rhs, size_t limit = 4096) {
        std::vector<size_t> changed;
        if (lhs.epoch != rhs.epoch || lhs.address != rhs.address || lhs.bytes.size() != rhs.bytes.size()) return changed;
        for (size_t i = 0; i < lhs.bytes.size() && changed.size() < limit; ++i)
            if (lhs.bytes[i] != rhs.bytes[i]) changed.push_back(i);
        return changed;
    }

    // Conservative transaction: read original, conditional write, read-back.
    // On read-back failure, no speculative rollback occurs; the target may
    // have changed concurrently. This operation is not atomic across processes.
    Result write_verified(uint64_t address, const void* expected, const void* desired, size_t size) {
        if (!expected || !desired || !valid_span(address, size) || size > 4096) return {Error::Invalid, 0};
        const uint64_t token = epoch();
        std::vector<uint8_t> before(size), after(size);
        auto r = read(address, before.data(), size);
        if (!r) return r;
        if (std::memcmp(before.data(), expected, size) != 0) return {Error::Mismatch, 0};
        r = write(address, desired, size);
        if (!r) return r;
        r = read(address, after.data(), size);
        if (!r || token != epoch() || std::memcmp(after.data(), desired, size) != 0)
            return {Error::VerifyFailed, 0};
        return {Error::Ok, size};
    }

    Result apply_change(uint64_t address, const void* expected,
                        const void* desired, size_t size, WriteReceipt& receipt) {
        if (!expected || !desired || !size || size > 4096) return {Error::Invalid, 0};
        const uint64_t token = epoch();
        // Copy before writing: an expected pointer may alias the target when
        // instrumenting the caller's own process. Never save changed bytes as
        // the "original" just because the caller supplied an aliased buffer.
        std::vector<uint8_t> original(static_cast<const uint8_t*>(expected),
                                      static_cast<const uint8_t*>(expected) + size);
        std::vector<uint8_t> applied(static_cast<const uint8_t*>(desired),
                                     static_cast<const uint8_t*>(desired) + size);
        auto result = write_verified(address, original.data(), applied.data(), size);
        if (result && token == epoch()) {
            receipt.epoch = token; receipt.address = address;
            receipt.original = std::move(original);
            receipt.applied = std::move(applied);
            receipt.active = true;
        }
        return result;
    }
    Result restore_change(WriteReceipt& receipt) {
        if (!receipt.active) return {Error::Invalid, 0};
        if (receipt.epoch != epoch()) return {Error::Stale, 0};
        const auto r = write_verified(receipt.address, receipt.applied.data(),
                                      receipt.original.data(), receipt.original.size());
        if (r) receipt.active = false;
        return r;
    }

    // Bounded incremental scanner on a worker. Read-only: callers supply
    // explicitly permitted regions. Job never modifies memory or takes a GL lock.
    std::future<ScanResult> scan_async(std::vector<Region> regions, std::vector<uint8_t> signature,
                                       size_t max_bytes = 8 * 1024 * 1024, size_t max_matches = 32,
                                       uint32_t max_duration_ms = 750) {
        auto promise = std::make_shared<std::promise<ScanResult>>();
        auto future = promise->get_future();
        const uint64_t token = epoch();
        if (signature.empty() || signature.size() > 1024 || max_bytes == 0 || max_bytes > 64 * 1024 * 1024 ||
            !max_matches || max_matches > 4096 || max_duration_ms == 0 || max_duration_ms > 10000 || pid() <= 0) {
            promise->set_value({Error::Invalid, token, 0, {}});
            return future;
        }
        {
            std::lock_guard<std::mutex> guard(worker_mu_);
            if (worker_stopping_ || tasks_.size() >= 8) {
                promise->set_value({Error::Busy, token, 0, {}});
                return future;
            }
            if (!worker_.joinable()) worker_ = std::thread([this] { worker_loop(); });
            tasks_.emplace_back([this, promise, token, regions = std::move(regions), signature = std::move(signature),
                                 max_bytes, max_matches, max_duration_ms] () mutable {
                promise->set_value(scan_impl(token, regions, signature, max_bytes, max_matches, max_duration_ms));
            });
        }
        worker_cv_.notify_one();
        return future;
    }
    void shutdown() {
        stop_requested_.store(true, std::memory_order_release);
        { std::lock_guard<std::mutex> guard(worker_mu_); worker_stopping_ = true; }
        worker_cv_.notify_all();
        if (worker_.joinable()) worker_.join();
        std::lock_guard<std::mutex> guard(worker_mu_);
        tasks_.clear();
    }

private:
    struct CacheEntry { uint64_t epoch = 0, time = 0; std::vector<uint8_t> bytes; };
    ScanResult scan_impl(uint64_t token, const std::vector<Region>& regions,
                         const std::vector<uint8_t>& signature, size_t max_bytes,
                         size_t max_matches, uint32_t max_duration_ms) {
        ScanResult result; result.epoch = token;
        if (token != epoch()) { result.error = Error::Stale; return result; }
        const uint64_t deadline = clock_ms() + max_duration_ms;
        constexpr size_t kChunk = 64 * 1024;
        std::vector<uint8_t> buf(kChunk + signature.size() - 1);
        for (const auto& reg : regions) {
            if (!reg.read || reg.end <= reg.begin) continue;
            uint64_t cursor = reg.begin;
            while (cursor < reg.end && result.bytes_read < max_bytes) {
                if (token != epoch()) { result.error = Error::Stale; return result; }
                if (stop_requested_.load(std::memory_order_acquire)) {
                    result.error = Error::Cancelled; return result;
                }
                if (clock_ms() >= deadline) { result.error = Error::Limit; return result; }
                const size_t size = size_t(std::min<uint64_t>(
                    std::min<uint64_t>(reg.end - cursor, kChunk), max_bytes - result.bytes_read));
                if (size == 0) break;
                // Overlap with next chunk to catch boundary-spanning signatures.
                const size_t extra = size >= signature.size() - 1 ?
                    size_t(std::min<uint64_t>(
                        std::min<uint64_t>(signature.size() - 1, reg.end - cursor - size),
                        max_bytes - result.bytes_read - size)) : 0;
                const auto r = read(cursor, buf.data(), size + extra);
                result.bytes_read += size + extra;
                if (r) {
                    const size_t available = size + extra;
                    for (size_t j = 0; j + signature.size() <= available; ++j) {
                        if (std::memcmp(buf.data() + j, signature.data(), signature.size()) == 0) {
                            result.matches.push_back(cursor + j);
                            if (result.matches.size() == max_matches) { result.error = Error::Ok; return result; }
                        }
                    }
                }
                cursor += size;
            }
        }
        result.error = token == epoch() ? Error::Ok : Error::Stale;
        return result;
    }
    void worker_loop() {
        for (;;) {
            std::function<void()> task;
            {
                std::unique_lock<std::mutex> lock(worker_mu_);
                worker_cv_.wait(lock, [this] { return worker_stopping_ || !tasks_.empty(); });
                if (worker_stopping_ && tasks_.empty()) break;
                task = std::move(tasks_.front()); tasks_.pop_front();
            }
            task();
        }
    }
    ReadFn read_; WriteFn write_;
    std::atomic<int> pid_{-1};
    std::atomic<uint64_t> base_{0}, epoch_{1};
    mutable std::mutex state_mu_, map_mu_, cache_mu_;
    std::vector<Region> regions_;
    uint64_t map_epoch_ = 0;
    std::unordered_map<uint64_t, CacheEntry> cache_;
    Metrics metrics_;
    std::mutex worker_mu_;
    std::condition_variable worker_cv_;
    std::thread worker_;
    bool worker_stopping_ = false;
    std::atomic<bool> stop_requested_{false};
    std::deque<std::function<void()>> tasks_;
};
} // namespace memv2
