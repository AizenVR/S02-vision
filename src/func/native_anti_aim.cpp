// VISION 1.0.198: camera-based yaw/pitch mode.
// The previous serializer trampoline is intentionally not installed. Two
// sessions terminated within seconds of its first call, before the payload
// had transformed a command. Reuse the verified Wolsaw orientation writer
// instead of injecting code into the game's networking methods.
#include "native_anti_aim.hpp"
#include "anti_aim_plan.hpp"
#include "combat.hpp"
#include "visuals.hpp"
#include "../ui/theme/theme.hpp"
#include "../game/player.hpp"
#include "../other/diag.hpp"
#include "../other/memory.hpp"
#include "../ui/bar.hpp"
#include "../ui/cfg.hpp"
#include <cmath>
#include <cstdint>

namespace native_anti_aim {
namespace {
constexpr long long kWriteIntervalMs = 40;
constexpr long long kDiagnosticsMs = 3000;

struct State {
    int pid{-1};
    std::uint64_t lib{};
    std::uint64_t local{};
    std::uint64_t epoch{};
    long long started_ms{};
    long long last_write_ms{};
    long long next_diag_ms{};
    bool baseline_ready{};
    float baseline_yaw{};
    float baseline_pitch{};
    bool active{};
};
State state{};
const char* message = "Desativado";

void publish(const char* value) noexcept {
    if (message == value) return;
    message = value;
    diag::log("ANTIAIM", "camera_mode=%s pid=%d active=%d",
              message, state.pid, int(state.active));
}

void reset() noexcept {
    state = State{};
    publish("Desativado");
}

anti_aim_plan::Settings current_settings() noexcept {
    anti_aim_plan::Settings s{};
    s.yaw_mode = cfg::exploits::anti_aim_yaw_mode;
    s.pitch_mode = cfg::exploits::anti_aim_pitch_mode;
    s.yaw_offset = cfg::exploits::anti_aim_yaw_offset;
    s.spin_speed = cfg::exploits::anti_aim_spin_speed;
    s.jitter_angle = cfg::exploits::anti_aim_jitter;
    s.jitter_rate = cfg::exploits::anti_aim_jitter_hz;
    return s;
}

} // namespace

void tick(bool requested, std::uint64_t local) noexcept {
    if (!requested) {
        if (state.pid != -1 || state.active) reset();
        return;
    }
    // Do not make simultaneous writes to the same yjp/kgd camera controller.
    // The active camera aimbot has priority whenever it is enabled.
    if (cfg::aim::enabled) {
        state.active = false;
        publish("Pausado: aimbot tem prioridade");
        return;
    }
    if (ui::bar::g_open) {
        state.active = false;
        publish("Pausado: menu aberto");
        return;
    }
    if (proc::pid <= 0 || !proc::lib || !obj_ptr(local) ||
        visuals::gameplay_paused() || visuals::local_player_address() != local ||
        !visuals::local_network_id() || !player::local(local)) {
        state.active = false;
        publish("Aguardando jogador local");
        return;
    }
    const auto camera = visuals::camera_telemetry();
    if (!visuals::camera_valid() ||
        (camera.source != 1 && camera.source != 2) ||
        camera.age_ms < 0 || camera.age_ms > 250 || !camera.sample_id) {
        state.active = false;
        publish("Aguardando camera atual");
        return;
    }

    const long long now = diag::now_ms();
    const std::uint64_t epoch = memv2::engine().epoch();
    if (state.pid != proc::pid || state.lib != proc::lib ||
        state.local != local || state.epoch != epoch || now < state.started_ms) {
        state = State{};
        state.pid = proc::pid;
        state.lib = proc::lib;
        state.local = local;
        state.epoch = epoch;
        state.started_ms = now;
        diag::log("ANTIAIM", "camera session pid=%d local=0x%llx epoch=%llu; serializer hooks disabled",
                  proc::pid, static_cast<unsigned long long>(local),
                  static_cast<unsigned long long>(epoch));
    }
    if (state.last_write_ms && now - state.last_write_ms < kWriteIntervalMs) return;
    state.last_write_ms = now;

    // Use the same direct, live camera matrix as the camera aimbot. The
    // serializer is not used: this moves the local camera and is not an
    // invisible/network anti-aim effect.
    const matrix view = visuals::view_matrix();
    const float fx = -view.m13, fy = -view.m23, fz = -view.m33;
    const float length = std::hypot(fx, std::hypot(fy, fz));
    if (!std::isfinite(length) || length < 0.01f) {
        state.active = false;
        publish("Direcao da camera invalida");
        return;
    }
    const float yaw = std::atan2(fx, fz) * 57.29577951308232f;
    const float pitch = -std::asin(std::fmax(-1.f, std::fmin(1.f, fy / length))) *
                        57.29577951308232f;
    if (!state.baseline_ready) {
        // A camera write becomes the next frame's input; accumulating a
        // fixed offset from that input would cause unbounded rotation.
        state.baseline_yaw = yaw;
        state.baseline_pitch = pitch;
        state.baseline_ready = true;
    }
    const auto settings = current_settings();
    const auto plan = anti_aim_plan::preview({state.baseline_pitch, state.baseline_yaw},
                                            static_cast<double>(now - state.started_ms),
                                            settings);
    if (!plan.valid || !std::isfinite(plan.angles.yaw) ||
        !std::isfinite(plan.angles.pitch)) {
        state.active = false;
        publish("Configuracao de angulo invalida");
        return;
    }
    // Fail closed if the scene or local actor changed before writing.
    if (epoch != memv2::engine().epoch() || local != visuals::local_player_address() ||
        proc::pid != state.pid || proc::lib != state.lib) {
        state.active = false;
        publish("Sessao mudou; aguardando");
        return;
    }
    const auto written = combat::write_camera_orientation(local,
                                                          plan.angles.yaw,
                                                          plan.angles.pitch);
    state.active = written.readback;
    publish(state.active ? "Camera local ajustada" : "Falha ao escrever orientacao da camera");
    if (!state.next_diag_ms || now >= state.next_diag_ms) {
        state.next_diag_ms = now + kDiagnosticsMs;
        diag::log("ANTIAIM", "mode=camera yaw_mode=%d pitch_mode=%d spin_speed=%.0f yaw=%.1f pitch=%.1f wrote=%d readback=%d pivot_a=%d pivot_b=%d network_hook=off",
                  settings.yaw_mode, settings.pitch_mode, settings.spin_speed,
                  plan.angles.yaw, plan.angles.pitch, int(written.wrote),
                  int(written.readback), int(written.pivot_a), int(written.pivot_b));
    }
}

void pause() noexcept { reset(); }
bool installed() noexcept { return state.active; }
const char* status() noexcept { return message; }
} // namespace native_anti_aim
