#pragma once
// Curtis-style independent aim computation. The game-memory adapter and
// rendering remain on the VISION owner thread; only immutable frame values
// cross into this worker. A worker result never writes to game memory.
#include "vibehack_aim_core.hpp"
#include "curtis_aim_math.hpp"
#include "aim_human_smooth.hpp"
#include "../other/memory_async_pipeline.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace vision_aim_worker {
struct Request {
    int pid{-1};
    uint64_t base{}, epoch{}, local{}, camera{}, sample{};
    uint32_t local_id{}, locked_id{};
    long long submitted_ms{};
    vibehack_aim::Vec3 eye{}, forward{};
    vibehack_aim::Angles current{};
    bool current_verified{};
    vibehack_aim::TargetMode mode{};
    float elapsed_seconds{}, smooth_ms{};
    bool sticky{};
    std::vector<vibehack_aim::Candidate> candidates;
};
struct Result {
    Request identity{};
    vibehack_aim::Candidate target{};
    vibehack_aim::Solution solution{};
    bool found{};
};
inline Result calculate(const Request& request) {
    struct Motion {
        int pid{-1};
        uint64_t epoch{}, local{}, camera{};
        uint32_t target{};
        vision_human_smooth::Velocity velocity{};
    };
    static thread_local Motion motion{};

    Result result{};
    result.identity = request;
    result.identity.candidates.clear(); // Avoid copying a large roster into the reply.
    if (request.pid <= 0 || !request.base || !request.epoch || !request.local ||
        !request.local_id || !request.camera || !request.sample ||
        request.submitted_ms <= 0 || !vibehack_aim::finite(request.eye) ||
        !vibehack_aim::finite(request.forward) ||
        request.candidates.size() > 64) {
        motion = {};
        return result;
    }
    for (const auto& candidate : request.candidates) {
        if (!vibehack_aim::valid(candidate, request.mode)) continue;
        if (request.sticky && candidate.id == request.locked_id) {
            result.target = candidate;
            result.found = true;
            break;
        }
        if (!result.found || vibehack_aim::preferable(candidate, result.target, request.mode)) {
            result.target = candidate;
            result.found = true;
        }
    }
    if (result.found) {
        if (motion.pid != request.pid || motion.epoch != request.epoch ||
            motion.local != request.local || motion.camera != request.camera ||
            motion.target != result.target.id) {
            motion = {};
            motion.pid = request.pid;
            motion.epoch = request.epoch;
            motion.local = request.local;
            motion.camera = request.camera;
            motion.target = result.target.id;
        }
        // The verified controller orientation is preferred. When unavailable,
        // derive the camera orientation from the validated view direction.
        vibehack_aim::Angles current = request.current;
        if (!request.current_verified &&
            !vibehack_aim::orientation(request.forward, current)) {
            motion = {};
            result.found = false;
            return result;
        }
        result.solution = vision_human_smooth::solve(
            request.eye, current, result.target.position,
            request.elapsed_seconds, request.smooth_ms, motion.velocity);
        if (!result.solution.valid) {
            motion = {};
            result.found = false;
        }
    } else {
        motion = {};
    }
    return result;
}
inline memv2::LatestPipeline<Request, Result>& service() {
    static memv2::LatestPipeline<Request, Result> worker(calculate);
    return worker;
}
inline void shutdown() { service().shutdown(); }
} // namespace vision_aim_worker
