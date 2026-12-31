#include "triggerbot.hpp"
#include "trigger_logic.hpp"
#include "curtis_auto_fire_visible.hpp"
#include "child_process.hpp"
#include "combat.hpp"
#include "visuals.hpp"
#include "../ui/cfg.hpp"
#include "../ui/bar.hpp"
#include "../game/game.hpp"
#include "../game/math.hpp"
#include "../game/player.hpp"
#include "../other/diag.hpp"
#include "imgui.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cerrno>
#include <condition_variable>
#include <csignal>
#include <cstdio>
#include <cstdint>
#include <mutex>
#include <thread>

namespace {
    trigger_logic::Tracker tracker{};
    char status_text[160] = "Desativado";
    int previous_pid = -1;
    std::uint64_t previous_epoch = 0;
    std::uint64_t previous_lib = 0;
    std::uint64_t previous_local = 0;
    std::uint32_t previous_local_id = 0;
    int previous_action_result = 0;
    long long last_status_log = 0;

    void show(const char* value) {
        std::snprintf(status_text, sizeof(status_text), "%s", value);
        if (cfg::trigger::enabled && diag::every(last_status_log, 2000))
            diag::log("TRIGGER", "status=%s pid=%d", value, proc::pid);
    }

    // A worker prevents InputManager's shell round-trip from blocking ImGui.
    // Pending taps are tied to the verified PID, target and one generation.
    struct TouchWorker {
        struct Request {
            int x = 0, y = 0, pid = -1;
            std::uint32_t target = 0;
            std::uint64_t generation = 0;
            long long requested_ms = 0;
        } request_data{};
        std::mutex mu;
        std::condition_variable cv;
        std::thread thread;
        bool stop = false, pending = false, busy = false;
        bool active = false;
        int active_pid = -1;
        std::uint32_t active_target = 0;
        std::uint64_t generation = 1;
        std::atomic<int> result{0}; // 0=idle 1=ok 2=unavailable 3=error 4=stale
        std::atomic<unsigned> sent{0};

        ~TouchWorker() {
            {
                std::lock_guard<std::mutex> lock(mu);
                stop = true;
                pending = false;
                active = false;
            }
            cv.notify_one();
            if (thread.joinable()) thread.join();
        }

        void cancel() {
            std::lock_guard<std::mutex> lock(mu);
            if (!active && !pending && active_target == 0) return;
            active = false;
            active_pid = -1;
            active_target = 0;
            ++generation;
            pending = false;
        }

        void track(int pid, std::uint32_t target) {
            std::lock_guard<std::mutex> lock(mu);
            if (active && active_pid == pid && active_target == target) return;
            active = target != 0 && pid > 0;
            active_pid = pid;
            active_target = target;
            ++generation;
            pending = false;
        }

        bool request(int x, int y, int pid, std::uint32_t target, long long now) {
            std::lock_guard<std::mutex> lock(mu);
            if (stop || pending || busy || !active || target == 0 ||
                pid != active_pid || target != active_target || now <= 0) return false;
            request_data = {x, y, pid, target, generation, now};
            pending = true;
            if (!thread.joinable()) thread = std::thread([this] { run(); });
            cv.notify_one();
            return true;
        }

        void run() {
            for (;;) {
                Request current;
                {
                    std::unique_lock<std::mutex> lock(mu);
                    cv.wait(lock, [&] { return stop || pending; });
                    if (stop) return;
                    current = request_data;
                    busy = true;
                    pending = false;
                }
                bool permitted = false;
                {
                    std::lock_guard<std::mutex> lock(mu);
                    permitted = active && !stop && generation == current.generation &&
                        active_pid == current.pid && active_target == current.target;
                }
                const long long now = diag::now_ms();
                if (!permitted || now < current.requested_ms ||
                    now - current.requested_ms > 175 || current.pid <= 0 ||
                    (::kill(current.pid, 0) != 0 && errno == ESRCH)) {
                    result.store(4, std::memory_order_release);
                } else {
                    char cx[16], cy[16];
                    std::snprintf(cx, sizeof(cx), "%d", current.x);
                    std::snprintf(cy, sizeof(cy), "%d", current.y);
                    char* args[] = {const_cast<char*>("input"), const_cast<char*>("tap"),
                                    cx, cy, nullptr};
                    const auto outcome = child_process::run("/system/bin/input", args);
                    result.store(outcome.code, std::memory_order_release);
                    if (outcome.code == 1) sent.fetch_add(1, std::memory_order_relaxed);
                    diag::log("TRIGGER", "tap result=%d fork_errno=%d exit=%d pos=%d,%d target=%u",
                              outcome.code, outcome.fork_errno, outcome.exit_code,
                              current.x, current.y, current.target);
                }
                {
                    std::lock_guard<std::mutex> lock(mu);
                    busy = false;
                }
            }
        }
    };

    TouchWorker& fire_touch_worker() { static TouchWorker instance; return instance; }

    bool request_touch(std::uint32_t target, long long now) {
        if (!std::isfinite(g_sw) || !std::isfinite(g_sh) || g_sw <= 0 || g_sh <= 0)
            return false;
        const float x = std::clamp(cfg::trigger::tap_x, 5.f, 95.f);
        const float y = std::clamp(cfg::trigger::tap_y, 5.f, 95.f);
        return fire_touch_worker().request(static_cast<int>(g_sw * x * .01f),
                               static_cast<int>(g_sh * y * .01f),
                               proc::pid, target, now);
    }

    Vector3 camera_eye(const matrix& m) {
        return {
            -(m.m11 * m.m41 + m.m12 * m.m42 + m.m13 * m.m43),
            -(m.m21 * m.m41 + m.m22 * m.m42 + m.m23 * m.m43),
            -(m.m31 * m.m41 + m.m32 * m.m42 + m.m33 * m.m43)};
    }

    bool finite(const Vector3& p) {
        return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
    }
}

const char* triggerbot::status_label() { return status_text; }

void triggerbot::pause() {
    tracker.reset();
    fire_touch_worker().cancel();
    std::snprintf(status_text, sizeof(status_text), "%s", "Pausado");
}

void triggerbot::tick() {
    const auto now = diag::now_ms();
    if (previous_pid != proc::pid || previous_lib != proc::lib ||
        previous_epoch != memv2::engine().epoch()) {
        pause();
        previous_pid = proc::pid;
        previous_lib = proc::lib;
        previous_epoch = memv2::engine().epoch();
        previous_local = 0;
        previous_local_id = 0;
    }
    if (!cfg::trigger::enabled) { pause(); show("Desativado"); return; }
    if (ui::bar::g_open) { pause(); show("Painel aberto"); return; }
    if (visuals::gameplay_paused() || !visuals::camera_valid()) {
        pause(); show("Sem jogador ou camera"); return;
    }
    const auto tele = visuals::camera_telemetry();
    if ((tele.source != 1 && tele.source != 2) || tele.age_ms < 0 ||
        tele.age_ms > 250 || !tele.sample_id) {
        pause(); show("Camera desatualizada"); return;
    }
    const std::uint64_t local = visuals::local_player_address();
    const std::uint32_t local_id = visuals::local_network_id();
    if (!obj_ptr(local) || !player::local(local) || !local_id) {
        pause(); show("Jogador local indisponivel"); return;
    }
    if (previous_local != local || previous_local_id != local_id) {
        pause();
        previous_local = local;
        previous_local_id = local_id;
    }
    const int local_team = player::team(local);
    if (local_team != 1 && local_team != 2) {
        pause(); show("Equipe invalida"); return;
    }

    const auto& view = visuals::view_matrix();
    const auto& projection = visuals::proj_matrix();
    const Vector3 eye = camera_eye(view);
    if (!finite(eye)) { pause(); show("Camera invalida"); return; }
    if (!combat::prepare_visibility(local)) {
        pause(); show("Aguardando geometria visivel"); return;
    }

    // Automatic Fire is based on any on-screen enemy with a verified clear ray.
    // It deliberately does not check the crosshair or a selected hitbox.
    curtis_auto_fire_visible::Choice best{};
    unsigned on_screen_count = 0;
    const float max_dist = std::clamp(cfg::trigger::max_dist, 1.f, 300.f);
    const auto inside_screen = [](const ImVec2& p) noexcept {
        return std::isfinite(p.x) && std::isfinite(p.y) &&
               p.x >= 0.f && p.x <= g_sw && p.y >= 0.f && p.y <= g_sh;
    };
    for (const auto& enemy : visuals::aim_candidates()) {
        if (!obj_ptr(enemy.object) || enemy.object == local || enemy.health <= 0 ||
            !enemy.net_id || !std::isfinite(enemy.distance) || enemy.distance < 0.f ||
            enemy.distance > max_dist || enemy.sampled_at_ms <= 0 ||
            now < enemy.sampled_at_ms || now - enemy.sampled_at_ms > 250) continue;
        const int team = player::team(enemy.object);
        if ((team != 1 && team != 2) || team == local_team || !finite(enemy.position))
            continue;
        Vector3 head = enemy.position;
        long long rig_sample = 0;
        if (!visuals::rig_bone(enemy, 10, head, &rig_sample) ||
            rig_sample <= 0 || now < rig_sample || now - rig_sample > 350) {
            head = enemy.position;
            head.y += 1.67f;
        }
        if (!finite(head)) continue;
        const Vector3 torso{(head.x + enemy.position.x) * .5f,
                            (head.y + enemy.position.y) * .5f,
                            (head.z + enemy.position.z) * .5f};
        ImVec2 foot_screen{}, torso_screen{}, head_screen{};
        const bool foot_on = world_to_screen(enemy.position, view, projection, foot_screen) &&
                             inside_screen(foot_screen);
        const bool torso_on = world_to_screen(torso, view, projection, torso_screen) &&
                              inside_screen(torso_screen);
        const bool head_on = world_to_screen(head, view, projection, head_screen) &&
                             inside_screen(head_screen);
        const bool projected = foot_on || torso_on || head_on;
        if (!projected) continue;
        ++on_screen_count;
        // Any unobstructed sample is enough, including a partially exposed enemy.
        // Fail closed when collision geometry is missing or outdated.
        const bool clear = (head_on && combat::line_of_sight(local, eye, head)) ||
                           (torso_on && combat::line_of_sight(local, eye, torso)) ||
                           (foot_on && combat::line_of_sight(local, eye, enemy.position));
        curtis_auto_fire_visible::consider(
            best, {enemy.net_id, enemy.distance, projected, clear}, max_dist);
    }
    const std::uint32_t best_id = best.id;

    fire_touch_worker().track(proc::pid, best_id);
    const bool fire = tracker.update(proc::pid, local_id, best_id, now,
                                     0.f, cfg::trigger::cooldown_ms);
    const int result = fire_touch_worker().result.load(std::memory_order_acquire);
    if (result != previous_action_result) {
        previous_action_result = result;
        if (result == 2) diag::log("TRIGGER", "Android input command unavailable");
        if (result == 3) diag::log("TRIGGER", "Android rejected input tap");
    }
    if (!best_id) {
        show(on_screen_count ? "Inimigos na tela sem linha de visao" :
                              "Nenhum inimigo visivel na tela");
        return;
    }
    if (!fire) { show("Intervalo entre disparos"); return; }
    if (request_touch(best_id, now)) show("Disparo solicitado");
    else show("Worker ocupado");
}
