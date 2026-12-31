
// ================================================================================
// Package distributed via @imguisource_bot
// Channel ImGui Source: @ImGui_Source_FIXNEY
// Channel shit src 🧨: @il2cpp_src
// ================================================================================

#include "Android_draw/draw.h"
#include "version.hpp"
#include "ui/ui_build.hpp"
#include "ui/theme/theme.hpp"
#include "ui/menu.hpp"
#include "ui/reference_visuals.hpp"
#include "ui/damage_overlay.hpp"
#include "ui/ambient_effects.hpp"
#include "ui/radar_overlay.hpp"
#include "ui/profile_async.hpp"
#include "ui/native_streaming.hpp"
#include "ui/bar.hpp"
#include "other/memory.hpp"
#include "game/game.hpp"
#include "game/world_probe.hpp"
#include "game/focus_policy.hpp"
#include "game/frame_watchdog.hpp"
#include <algorithm>
#include "other/render_frame_policy.hpp"
#include "ui/overlay_viewport_policy.hpp"
#include "game/name_prefetch_policy.hpp"
#include "func/visuals.hpp"
#include "func/external_chams.hpp"
#include "func/combat.hpp"
#include "func/curtis_skins.hpp"
#include "func/curtis_silent_runtime.hpp"
#include "func/aim_worker.hpp"
#include "func/exploits.hpp"
#include "func/native_third_person.hpp"
#include "func/native_recoil.hpp"
#include "func/native_anti_aim.hpp"
#include "func/triggerbot.hpp"
#include "func/native_movement.hpp"
#include "func/native_peeker.hpp"
#include "func/recoil_writer_interlock.hpp"
#include "game/offsets_authoritative_110.hpp"
#include "game/source_catalog_110.hpp"
#include "protect/oxorany.hpp"
#include "protect/license.hpp"
#include "ui/preview/stage.h"
#include "ui/weapon_icon.hpp"
#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <chrono>
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>

static void print_status(const char* status) {
    diag::log("STATUS", "%s", status);
}

// The overlay owns a SurfaceFlinger surface created through
// ANativeWindowCreator. Nothing but this process can release it, so dying on a
// signal leaks that surface every single time. The main loop used to be
// `while (true)`, which left shutdown() unreachable: the surface was leaked on
// every exit, and the leaks pile up until the compositor is under pressure -
// which is when the game loses its own surface and goes down with it.
static volatile std::sig_atomic_t g_running = 1;
static volatile std::sig_atomic_t g_stop_signal = 0;
static volatile std::sig_atomic_t g_sighup_seen = 0;

extern "C" void on_stop_signal(int sig) {
    if (sig == SIGHUP) {
        // A terminal app can hang up its PTY when temporarily backgrounded.
        // This does not mean the game exited; the PID/session watchdog owns
        // game lifecycle. Do not tear down the overlay on a PTY hangup.
        g_sighup_seen = 1;
        return;
    }
    g_stop_signal = sig;
    g_running = 0;   // async-signal-safe: flag stores only
}

static void install_signal_handlers() {
    struct sigaction sa {};
    sa.sa_handler = on_stop_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;                 // no SA_RESTART: let the loop notice at once
    ::sigaction(SIGTERM, &sa, nullptr);
    ::sigaction(SIGINT, &sa, nullptr);
    ::sigaction(SIGHUP, &sa, nullptr);
    ::signal(SIGPIPE, SIG_IGN);      // a closed stdout must not kill the overlay
}

// Start the game once per overlay session. This binary does not automatically
// attach to a game process launched by another means later.
// Android may retain the game's Linux process after the app window is closed.
// The launcher owns only newly started sessions. Before opening a new one,
// request a clean stop and verify that the old process really disappeared.
// Never attach to a preexisting process or continue if the stop fails.
static bool prepare_fresh_game_session() {
    const int existing_pid = get_pid();
    if (existing_pid <= 0) return true;

    diag::log("SESSION", "previous game process remains pid=%d; requesting force-stop", existing_pid);
    const int rc = ::system("am force-stop com.axlebolt.standoff2");
    if (rc != 0) {
        diag::log("ERROR", "force-stop failed rc=%d; refusing to attach to existing game", rc);
        return false;
    }

    // The ActivityManager command can return before the process has exited.
    for (int attempt = 0; attempt < 50; ++attempt) {
        if (get_pid() <= 0) {
            diag::log("SESSION", "previous process stopped; starting a fresh game session");
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    diag::log("ERROR", "game process still present after force-stop pid=%d; startup cancelled", get_pid());
    return false;
}

static bool launch_standoff() {
    // Start the game's launcher activity directly. Avoid initializing a second
    // Android runtime through monkey unless the activity cannot be resolved.
    int rc = ::system("am start -a android.intent.action.MAIN -c android.intent.category.LAUNCHER -p com.axlebolt.standoff2 >/dev/null 2>&1");
    if (rc != 0) {
        diag::log("WARN", "direct activity launch failed rc=%d; trying package launcher", rc);
        rc = ::system("monkey -p com.axlebolt.standoff2 -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1");
    }
    diag::log(rc == 0 ? "INFO" : "ERROR", "game launch command exit=%d", rc);
    return rc == 0;
}

// Distinguish SystemUI (notification shade / quick settings / lockscreen) from
// a genuine foreground app switch. A status bar is not a closed game session.
static al_focus::State game_foreground_state() {
    FILE* pipe = ::popen("dumpsys window 2>/dev/null | grep -E 'mCurrentFocus=|mFocusedApp='", "r");
    if (!pipe) return al_focus::State::Unknown;
    char line[1024];
    al_focus::Evidence evidence;
    while (::fgets(line, sizeof(line), pipe)) evidence.accept(line);
    ::pclose(pipe);
    return evidence.state();
}

// The currently focused window is the source of truth for temporary IME
// transitions. `dumpsys input_method` exposes service-level visibility flags
// that can remain true after the keyboard window has disappeared. Treating
// those flags as focus kept the camera/input pipeline parked indefinitely.
// A focused IME window is still classified as InputMethod by focus_policy.hpp.

// /proc parsing is cheap and does not communicate with the game process.
// Values are diagnostics only; the renderer does not change frame rate.
static long read_proc_kb(const char* path, const char* key) {
    FILE* f = std::fopen(path, "r");
    if (!f) return -1;
    char line[256];
    long result = -1;
    const size_t n = std::strlen(key);
    while (std::fgets(line, sizeof(line), f)) {
        if (std::strncmp(line, key, n) != 0) continue;
        char* p = line + n;
        while (*p == ' ' || *p == '\t') ++p;
        if (std::sscanf(p, "%ld", &result) != 1) result = -1;
        break;
    }
    std::fclose(f);
    return result;
}

void al_print_native_banner();
int al_native_sync_assets(const char* launcher, const char* directory, bool force);

int main(int argc, char** argv) {
    if (argc == 5 && argv && argv[1] &&
        std::strcmp(argv[1], "--sync-assets") == 0) {
        if (std::strcmp(argv[4], "0") != 0 && std::strcmp(argv[4], "1") != 0) return 2;
        return al_native_sync_assets(argv[2], argv[3], std::strcmp(argv[4], "1") == 0);
    }
    if (argc > 1 && argv && argv[1] && std::strcmp(argv[1], "--banner") == 0) {
        al_print_native_banner();
        return 0;
    }
    // This diagnostic is handled before game startup: it checks the native UI,
    // not just the version printed by the shell wrapper.
    if (argc > 1 && argv && argv[1] && std::strcmp(argv[1], "--ui-build") == 0) {
        std::puts(AL_UI_BUILD_ID);
        return 0;
    }
    // The launcher checks this before opening the game or initializing the UI.
    if (argc > 1 && argv && argv[1] && std::strcmp(argv[1], "--version") == 0) {
        std::puts("VISION " AL_RELEASE_VERSION);
        return 0;
    }
    const int stdout_flags = ::fcntl(STDOUT_FILENO, F_GETFL, 0);
    if (stdout_flags >= 0) ::fcntl(STDOUT_FILENO, F_SETFL, stdout_flags | O_NONBLOCK);
    const int instance_lock = ::open("/data/local/tmp/VISION.lock", O_CREAT | O_RDWR, 0600);
    // The launcher stops the previous copy before starting this one, but the
    // old process can still hold the lock for a few milliseconds while it
    // unwinds. Retry briefly instead of refusing: giving up here is what made
    // a relaunch look like it had silently failed.
    bool owned = false;
    if (instance_lock >= 0) {
        for (int attempt = 0; attempt < 40; ++attempt) {
            if (flock(instance_lock, LOCK_EX | LOCK_NB) == 0) { owned = true; break; }
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
    }
    if (!owned) {
        diag::log("ERROR", "another VISION instance still owns the overlay after 1s; refusing duplicate menu");
        if (instance_lock >= 0) ::close(instance_lock);
        return 2;
    }
    // ---- expiration check (hardcoded, no storage) ----
    if (license::expired()) {
        fprintf(stderr, "EXPIRED\n");
        diag::log("LICENSE", "EXPIRED — refusing to start");
        if (instance_lock >= 0) ::close(instance_lock);
        return 1;
    }
    {
        char _tb[64];
        license::format_remaining(_tb, sizeof(_tb));
        diag::log("LICENSE", "time remaining: %s", _tb);
    }

    // Do not attach to an old process: terminate it, wait for a clean state,
    // and only then start a new game process owned by this launcher session.
    if (!prepare_fresh_game_session()) {
        if (instance_lock >= 0) ::close(instance_lock);
        return 3;
    }

    install_signal_handlers();
    diag::install_crash_handler();
#if defined(__aarch64__)
    diag::banner("VISION " AL_RELEASE_VERSION " | target Standoff2 1.1.0 | abi arm64-v8a");
#elif defined(__x86_64__)
    diag::banner("VISION " AL_RELEASE_VERSION " | target Standoff2 1.1.0 | abi x86_64");
#else
    diag::banner("VISION " AL_RELEASE_VERSION " | target Standoff2 1.1.0 | abi unknown");
#endif
    diag::log("PROFILE", "build=%s offsets=%s libunity_build_id=%s declared_dump_sha256=%s",
              AL_RELEASE_VERSION, astra::offsets::kProfileName,
              astra::offsets::kLibUnityBuildId, astra::offsets::kDumpCsSha256);
    diag::log("CATALOG", "remap identity=%s weapon_labels=%zu aliases=%zu literal_labels=%zu typeinfo_conflicts=%zu imported_rvas=0",
              source_catalog110::matching_build_identity() ? "match" : "unverified",
              source_catalog110::kRemapWeaponNames.size(),
              source_catalog110::kDisplayAliases.size(),
              source_catalog110::kDiagnosticLabels.size(),
              source_catalog110::kConflicts.size());
    // A unique, reproducible marker for the actually compiled native binary.
    // This makes stale-launcher reports distinguishable from source updates.
    diag::log("BUILDVERIFY", "version=%s ui=%s compiled=%s_%s",
              AL_RELEASE_VERSION, AL_UI_BUILD_ID, __DATE__, __TIME__);
    // The profile identity is a declaration from the supplied file, not a
    // runtime integrity proof of the game's currently loaded library.
    // Let Android start loading the game *before* the overlay's GL/UI setup.
    // Initialization overlaps with the game's startup instead of delaying it.
    print_status(oxorany("Launching game..."));
    const bool launch_ok = launch_standoff();
    const long long launch_started_ms = diag::now_ms();
    if (!launch_ok) {
        diag::log("SESSION", "game launch failed; no overlay will remain running");
        if (instance_lock >= 0) ::close(instance_lock);
        diag::close_log();
        return 4;
    }
    screen_config();

    int max_size = (displayInfo.height > displayInfo.width ? displayInfo.height : displayInfo.width);
    int min_size = (displayInfo.height < displayInfo.width ? displayInfo.height : displayInfo.width);

    diag::log("BOOT", "screen=%dx%d orientation=%d",
              displayInfo.width, displayInfo.height, displayInfo.orientation);
    g_sw = static_cast<float>(max_size);
    g_sh = static_cast<float>(min_size);

    native_window_screen_x = max_size;
    // Use the actual visible display dimensions instead of an oversize square.
    // 2340x1080 formerly allocated a 2340x2340 compositing surface.
    native_window_screen_y = min_size;

    diag::log("INFO", "display width=%d height=%d orientation=%d overlay=%dx%d",
              displayInfo.width, displayInfo.height, displayInfo.orientation,
              native_window_screen_x, native_window_screen_y);
    if (!initGUI_draw(native_window_screen_x, native_window_screen_y, true)) {
        diag::log("ERROR", "initGUI_draw failed");
        return -1;
    }
    diag::log("INFO", "GUI initialized");
    if (weapon_icon_draw::initialize_atlas()) {
        diag::log("WEAPON", "icon atlas ready (GL preloaded)");
    } else {
        diag::log("WEAPON", "icon atlas not available; safe placeholder will be drawn");
    }

    touch::init(max_size, min_size, (uint8_t)displayInfo.orientation);

    // The game launch was issued before GUI initialization.
    // Bind the PID as soon as it appears; do not wait for the Unity library.
    game::init();

    static float alpha = 0.f;
    static bool prev = false;
    static bool waiting_status = true;
    int session_pid = -1;
    bool launch_retry_issued = false;
    long long last_session_check_ms = 0;
    long long game_pid_missing_since_ms = 0;
    bool reported_hup = false;
    frame_watchdog::Monitor frame_monitor;
    render_frame_policy::Controller render_budget;
    std::atomic<bool> stop_frame_watcher{false};

    // Focus checks are asynchronous. Notification shade / quick settings
    // temporarily take window focus; they must not end the game session.
    // Other-app focus parks sampling; it never destroys a still-running game
    // session. The PID and module identity are checked separately below.
    std::atomic<int> watch_pid{-1};
    std::atomic<bool> stop_watcher{false};
    std::atomic<al_focus::State> observed_focus{al_focus::State::Unknown};
    std::thread focus_watcher([&]() {
        al_focus::SessionGate focus_session;
        al_focus::State last_logged = al_focus::State::Unknown;
        while (!stop_watcher.load()) {
            if (watch_pid.load() > 0) {
                const al_focus::State focus = game_foreground_state();
                observed_focus.store(focus, std::memory_order_relaxed);
                if (focus != last_logged) {
                    if (last_logged != al_focus::State::Unknown &&
                        last_logged != al_focus::State::Game &&
                        focus == al_focus::State::Game) {
                        diag::log("FOCUS", "resumed after %s; input and snapshots rearmed",
                                  al_focus::name(last_logged));
                    }
                    diag::log("FOCUS", "window=%s", al_focus::name(focus));
                    last_logged = focus;
                }
                // A settings activity can outlive seven seconds. Never tear
                // down a live game session solely because focus moved away.
                const auto event = focus_session.observe(focus, diag::now_ms());
                if (event == al_focus::SessionEvent::Parked)
                    diag::log("FOCUS", "parked: other app in foreground; awaiting game focus");
                else if (event == al_focus::SessionEvent::Resumed)
                    diag::log("FOCUS", "game focus restored; resuming fresh snapshots");
            }
            // Observe temporary UI transitions more promptly without
            // polling Android's window service at render-frame frequency.
            const int sleep_passes =
                last_logged == al_focus::State::Game ? 20 : 10;
            for (int i = 0; i < sleep_passes && !stop_watcher.load(); ++i)
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    });

    // Passive UI watchdog: if the renderer blocks, identify the precise stage
    // instead of declaring a generic freeze. Do not interrupt GL on a worker.
    std::thread frame_watcher([&]() {
        long long last_alert_ms = 0;
        while (!stop_frame_watcher.load()) {
            const long long now = diag::now_ms();
            const auto snapshot = frame_monitor.inspect(now);
            if (snapshot.stage != frame_watchdog::Stage::Idle &&
                snapshot.elapsed_ms >= 1500 && now - last_alert_ms >= 5000) {
                last_alert_ms = now;
                diag::log("FREEZE", "render stalled phase=%s detail=%s elapsed_ms=%lld",
                          frame_watchdog::name(snapshot.stage),
                          snapshot.stage == frame_watchdog::Stage::Esp ?
                              visuals::work_stage_name() :
                              snapshot.stage == frame_watchdog::Stage::Combat ?
                              combat::work_stage_name() : "n/a", snapshot.elapsed_ms);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
        }
    });

    while (g_running) {
        frame_monitor.enter(frame_watchdog::Stage::Session, diag::now_ms());
        if (g_sighup_seen && !reported_hup) {
            reported_hup = true;
            diag::log("SESSION", "terminal SIGHUP received; game session remains active");
        }
        const auto frame_started = std::chrono::steady_clock::now();
        // Runtime expiration check — auto-eject
        if (license::expired()) {
            diag::log("LICENSE", "EXPIRED during runtime — auto-ejecting overlay");
            fprintf(stderr, "EXPIRED\n");
            break;
        }

        // When /proc/<pid>/cmdline temporarily disappears, avoid doing
        // remote-memory work against an uncertain PID. Keep the UI alive
        // during the grace period; do not interpret this as a new game.
        const bool pid_grace = session_pid > 0 && game_pid_missing_since_ms != 0;
        bool run = pid_grace ? proc::lib != 0 : game::valid();
        if (session_pid == -1 && proc::pid > 0) {
            session_pid = proc::pid;
            watch_pid = session_pid;
            diag::log("SESSION", "game session bound early pid=%d", session_pid);
        }
        // Preserve the identity of the launched game. No reattach if a PID
        // disappears or the player relaunches the game normally.
        if (session_pid > 0) {
            const long long now_ms = diag::now_ms();
            if (now_ms - last_session_check_ms >= 1000) {
                last_session_check_ms = now_ms;
                if (pid_matches_game(session_pid)) {
                    if (game_pid_missing_since_ms)
                        diag::log("PID", "bound game pid=%d validated again after transient loss", session_pid);
                    game_pid_missing_since_ms = 0;
                } else {
                    if (game_pid_missing_since_ms == 0) {
                        game_pid_missing_since_ms = now_ms;
                        const long available_at_loss = read_proc_kb("/proc/meminfo", "MemAvailable:");
                        char game_status_path[64];
                        std::snprintf(game_status_path, sizeof(game_status_path),
                                      "/proc/%d/status", session_pid);
                        const long game_rss_at_loss = read_proc_kb(game_status_path, "VmRSS:");
                        diag::log("PID", "bound game pid=%d cmdline temporarily unavailable "
                                  "mem_available_kb=%ld game_rss_kb=%ld",
                                  session_pid, available_at_loss, game_rss_at_loss);
                    }
                    if (now_ms - game_pid_missing_since_ms >= 5000) {
                        diag::log("SESSION", "game pid=%d unavailable for 5s; stopping overlay", session_pid);
                        break;
                    }
                }
            }
        } else {
            const long long waited_ms = diag::now_ms() - launch_started_ms;
            // Android's ActivityManager may report command success without an
            // actual application process. Retry through package launch once.
            if (!launch_retry_issued && waited_ms >= 8000) {
                launch_retry_issued = true;
                diag::log("SESSION", "no game PID after 8s; retrying package launcher once");
                const int retry_rc = ::system("monkey -p com.axlebolt.standoff2 -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1");
                diag::log(retry_rc == 0 ? "INFO" : "ERROR", "package launcher retry exit=%d", retry_rc);
            }
            if (waited_ms >= 45000) {
                diag::log("ERROR", "game process not detected after 45s; closing overlay (check package installation, activity and permissions)");
                break;
            }
        }

        // One lightweight memory snapshot every 30 seconds helps determine
        // whether a later game death correlates with low available RAM.
        static long long last_health_log = 0;
        if (diag::every(last_health_log, 30000)) {
            const long overlay_rss = read_proc_kb("/proc/self/status", "VmRSS:");
            const long available = read_proc_kb("/proc/meminfo", "MemAvailable:");
            char game_status[64];
            std::snprintf(game_status, sizeof(game_status), "/proc/%d/status", session_pid);
            const long game_rss = session_pid > 0 ? read_proc_kb(game_status, "VmRSS:") : -1;
            diag::log("HEALTH", "overlay_rss_kb=%ld game_rss_kb=%ld mem_available_kb=%ld",
                      overlay_rss, game_rss, available);
        }

        // Decide the GPU budget BEFORE building this ImGui frame.  When a
        // frame is not submitted, live player/camera/aim state still advances,
        // but ESP draw geometry is not needlessly generated and discarded.
        const al_focus::State focus = observed_focus.load(std::memory_order_relaxed);
        const bool occluded = focus == al_focus::State::OtherApp ||
            focus == al_focus::State::SystemUi || focus == al_focus::State::InputMethod ||
            focus == al_focus::State::GameDialog;
        // A keyboard or system dialog may consume the release event of a
        // previous touch. Release ImGui's held pointer on both boundaries.
        // The OS keyboard and actual game process are not restarted.
        static al_focus::State last_frame_focus = al_focus::State::Unknown;
        if (focus != last_frame_focus) {
            if (last_frame_focus == al_focus::State::Game ||
                (focus == al_focus::State::Game &&
                 last_frame_focus != al_focus::State::Unknown)) {
                touch::reset_interaction();
                diag::log("FOCUS", "touch state cleared for %s -> %s",
                          al_focus::name(last_frame_focus), al_focus::name(focus));
            }
            last_frame_focus = focus;
        }
        const bool menu_active = ui::bar::g_open || ui::bar::g_alpha > 0.001f;
        const bool live_visuals = run && (visuals::needs_live_render() ||
                                          cfg::ambient::rain || cfg::ambient::snow);
        // Apply the focus transition even when the GPU frame is skipped.
        // The first gameplay frame after a dialog must fetch fresh snapshots.
        visuals::set_remote_sampling_allowed(!occluded);
        const bool submit_this_frame = render_budget.submit_frame(menu_active, live_visuals, occluded);
        frame_monitor.enter(frame_watchdog::Stage::DrawBegin, diag::now_ms());
        drawBegin();

        // The Android display rotation is not the orientation of our forced
        // landscape SurfaceFlinger overlay. On arm64 some devices report
        // orientation=0 even though the ImGui viewport is 2340x1080.
        // Use the actual render viewport; never infer layout from ABI.
        const ImGuiIO& viewport_io = ImGui::GetIO();
        const float viewport_width = viewport_io.DisplaySize.x > 0.f
            ? viewport_io.DisplaySize.x : static_cast<float>(native_window_screen_x);
        const float viewport_height = viewport_io.DisplaySize.y > 0.f
            ? viewport_io.DisplaySize.y : static_cast<float>(native_window_screen_y);
        const bool is_landscape = overlay_viewport_policy::is_landscape(
            viewport_width, viewport_height);
        static int last_reported_viewport = -1;
        const int viewport_mode = is_landscape ? 1 : 0;
        if (viewport_mode != last_reported_viewport) {
            last_reported_viewport = viewport_mode;
            diag::log("VIEWPORT", "render=%.0fx%.0f device_orientation=%d landscape=%d",
                      viewport_width, viewport_height, displayInfo.orientation,
                      int(is_landscape));
        }

        // Only synthesize game touch input while the actual game window is
        // focused and the rendered viewport is valid.
        combat::set_input_context({
            focus == al_focus::State::Game && is_landscape,
            viewport_width, viewport_height, static_cast<int>(displayInfo.orientation)});
        // Cancel pending fire requests immediately on foreground transitions,
        // not only on the next scheduled combat frame.
        if (!run || focus != al_focus::State::Game || !is_landscape || occluded) {
            triggerbot::pause();
            native_anti_aim::pause();
        }

        if (run && !prev) {
            print_status(oxorany("Game detected"));
            print_status(oxorany("Starting cheat..."));
            prev = true;
            waiting_status = false;
        } else if (!run && prev) {
            print_status(oxorany("Game closed"));
            print_status(oxorany("Waiting game..."));
            prev = false;
            waiting_status = true;
        } else if (!run && !waiting_status) {
            print_status(oxorany("Waiting game..."));
            waiting_status = true;
        }

        if (!is_landscape) {
            combat::stop_input();
            // Pause memory-dependent operations but preserve user preferences.
            recoil_writer_interlock::instance().request(recoil_writer_interlock::Owner::None);
            native_third_person::pause();
    native_recoil::pause();
    native_peeker::pause();
    native_movement::pause();
    native_anti_aim::pause();
    triggerbot::pause();
        }
        if (is_landscape) {
            ImGuiIO& io = ImGui::GetIO();
            float dt = io.DeltaTime;
            if (dt <= 0.f || dt > 0.1f) dt = 0.016f;

            float target = run ? 1.f : 0.f;
            float spd = run ? 4.f : 6.f;

            if (alpha < target) {
                alpha += dt * spd;
                if (alpha > target) alpha = target;
            } else if (alpha > target) {
                alpha -= dt * spd;
                if (alpha < target) alpha = target;
            }

            ui::bar::set_game_alpha(alpha);
            if (submit_this_frame && run && focus == al_focus::State::Game && is_landscape)
                reference_visuals::render_cinematic(ImGui::GetIO().DisplaySize);
            if (submit_this_frame && run && focus == al_focus::State::Game && is_landscape)
                reference_visuals::render_ambient(
                    true, ImGui::GetIO().DisplaySize, dt, render_budget.reduced());

            if (alpha > 0.001f) {
                frame_monitor.enter(frame_watchdog::Stage::Menu, diag::now_ms());
                ui::menu::render();
            }
            recoil_writer_interlock::instance().request(
                run && proc::lib != 0 && game_pid_missing_since_ms == 0
                    ? (cfg::recoil::no_recoil
                        ? recoil_writer_interlock::Owner::NoRecoil
                        : recoil_writer_interlock::Owner::None)
                    : recoil_writer_interlock::Owner::None);

            if (run && proc::lib != 0 &&
                name_prefetch_policy::can_sample_remote(game_pid_missing_since_ms != 0)) {
                // Keep remote-memory stages paused during PID uncertainty.
                // The renderer/input loop still advances normally.
                // Keep each potentially expensive stage independently visible.
                frame_monitor.enter(frame_watchdog::Stage::LibCheck, diag::now_ms());
                // Keep the reader fully idle between limited UI frames.
                // A chat keyboard is not a gameplay camera; rendering it at
                // 60 Hz competes with the game's own UI compositor.
                if (!occluded || submit_this_frame) {
                    game::check_lib(proc::lib);
                    frame_monitor.enter(frame_watchdog::Stage::Esp, diag::now_ms());
                    visuals::draw(submit_this_frame, render_budget.reduced());
                    if (submit_this_frame && focus == al_focus::State::Game) {
                        vision_external_chams::draw();
                        visuals::draw_skeleton_overlay(); // Above both Chams implementations
                    } else vision_external_chams::pause();
                    world_probe::tick(diag::now_ms());
                    if (submit_this_frame && focus == al_focus::State::Game &&
                        cfg::world::bomb_timer)
                        world_probe::draw(diag::now_ms());
                    frame_monitor.enter(frame_watchdog::Stage::Combat, diag::now_ms());
                    combat::tick();
                    // Independent trigger input; no Aimbot enable prerequisite.
                    if (focus == al_focus::State::Game && is_landscape)
                        triggerbot::tick();
                    else triggerbot::pause();
                    curtis_silent::publish(focus == al_focus::State::Game && is_landscape);
                    frame_monitor.enter(frame_watchdog::Stage::Exploits, diag::now_ms());
                    exploits::tick();
                    // Curtis Anti-Aim is UI-only in the supplied archive. Use
                    // the existing, explicitly local VISION camera adapter.
                    if (focus == al_focus::State::Game && is_landscape)
                        native_anti_aim::tick(cfg::exploits::anti_aim,
                            !visuals::gameplay_paused() ? visuals::local_player_address() : 0);
                    else native_anti_aim::pause();
                }
                // V2 measures the real Linux memory backend. This telemetry is
                // O(1) and logs at most once per ten seconds, never per frame.
                static long long last_memory_v2_health = 0;
                if (diag::every(last_memory_v2_health, 10000)) {
                    const auto m = memv2::engine().metrics();
                    diag::log("MEMV2", "pid=%d epoch=%llu reads=%llu fail=%llu bytes=%llu "
                              "writes=%llu fail=%llu bytes=%llu slow_r=%llu slow_w=%llu",
                              proc::pid, (unsigned long long)memv2::engine().epoch(),
                              (unsigned long long)m.read_ok, (unsigned long long)m.read_fail,
                              (unsigned long long)m.read_bytes, (unsigned long long)m.write_ok,
                              (unsigned long long)m.write_fail, (unsigned long long)m.write_bytes,
                              (unsigned long long)m.slow_reads, (unsigned long long)m.slow_writes);
                }
            } else {
                combat::stop_input();
                // Game/PID may be temporarily unresolved. Pause remote work
                // without erasing UI choices; session changes are validated
                // separately before another memory operation can resume.
                    // Restore features while the target process is still bound.
                    native_recoil::pause();
                native_peeker::pause();
    native_movement::pause();
    native_anti_aim::pause();
    triggerbot::pause();
                native_third_person::pause();
            }
        }

        if (submit_this_frame && is_landscape) {
            koch_damage_overlay::render(run && focus == al_focus::State::Game &&
                proc::lib != 0 && game_pid_missing_since_ms == 0,
                ImGui::GetIO().DisplaySize, diag::now_ms(),
                proc::pid, proc::lib, memv2::engine().epoch());
            reference_visuals::render_crosshair(run && focus == al_focus::State::Game, ImGui::GetIO().DisplaySize);
            reference_visuals::render_hud(run && focus == al_focus::State::Game, ImGui::GetIO().DisplaySize);
            reference_visuals::render_radar(run && focus == al_focus::State::Game, ImGui::GetIO().DisplaySize);
        }
        frame_monitor.enter(frame_watchdog::Stage::Preview, diag::now_ms());
        // 3D preview is only needed with the menu open. Free its animation
        // matrices, source blobs and texture after a short idle interval.
        // Reload happens on demand when the menu is reopened.
        static long long menu_closed_at = 0;
        static bool idle_preview_released = false;
        if (ui::bar::g_open) {
            menu_closed_at = 0;
            idle_preview_released = false;
        } else {
            if (!menu_closed_at) menu_closed_at = diag::now_ms();
            if (!idle_preview_released && diag::now_ms() - menu_closed_at >= 4000) {
                preview::release_idle();
                idle_preview_released = true;
                diag::log("HEALTH", "idle 3D preview resources released; weapon icons preserved");
            }
        }
        frame_monitor.enter(frame_watchdog::Stage::DrawEnd, diag::now_ms());
        if (submit_this_frame) {
            if (!drawEnd()) {
                diag::log("EGL", "eglSwapBuffers failed error=0x%x; ending overlay session", eglGetError());
                break;
            }
        } else ImGui::EndFrame();  // Retire the ImGui frame without a GL submit.
        frame_monitor.finish();
        static render_timing::Window render_window;
        static unsigned skipped_esp_draws = 0;
        if (!submit_this_frame) ++skipped_esp_draws;
        static long long last_render_stats = diag::now_ms();
        // Keep active GPU submissions evenly paced. Under sustained load
        // the renderer reduces optional draw effects, not active frame rate.
        if (submit_this_frame) {
            const auto frame_render_sample = last_render_timing();
            render_window.add(frame_render_sample);
            const bool render_budget_eligible = run && is_landscape &&
                !menu_active && live_visuals && !occluded && !visuals::gameplay_paused();
            // GL swap stalls also indicate compositor/GPU contention, common
            // while the game opens heavy UI. Reduce only optional effects.
            render_budget.observe_compositor(frame_render_sample.submit_ms,
                                             frame_render_sample.swap_ms,
                                             render_budget_eligible);
        }
        if (diag::every(last_render_stats, 5000)) {
            const auto a = render_window.average();
            const auto p = render_window.peak;
            diag::log("RENDERPERF",
                      "frames=%llu display_avg=%.2f display_max=%.2f begin_avg=%.2f begin_max=%.2f "
                      "submit_avg=%.2f submit_max=%.2f swap_avg=%.2f swap_max=%.2f "
                      "gpu_target_hz=%d render_throttled=%d submit_ema_ms=%.2f "
                      "skipped_esp_draws=%u",
                      (unsigned long long)render_window.count, a.display_ms, p.display_ms,
                      a.begin_ms, p.begin_ms, a.submit_ms, p.submit_ms, a.swap_ms, p.swap_ms,
                      render_budget.gpu_target_hz(menu_active, live_visuals, occluded),
                      int(render_budget.reduced()), render_budget.average_submit_ms(),
                      skipped_esp_draws);
            render_window.reset();
            skipped_esp_draws = 0;
        }
        // Keep spectator ESP smooth at 60 Hz. Use the 20 Hz idle cadence only
        // while loading or when there is no valid spectator camera to draw.
        const bool low_power_idle = run && !ui::bar::g_open &&
            visuals::gameplay_paused() && !visuals::spectator_esp_active();
        std::this_thread::sleep_until(frame_started +
            std::chrono::microseconds(render_budget.interval_us(low_power_idle)));
    }

    // Reached now that the loop has an exit condition. Order matters: the GL
    // resources the preview owns must go before the renderer backend and the
    // ImGui context that shutdown() destroys.
    frame_monitor.finish();
    stop_frame_watcher = true;
    stop_watcher = true;
    if (frame_watcher.joinable()) frame_watcher.join();
    if (focus_watcher.joinable()) focus_watcher.join();
    if (g_stop_signal) diag::log("SESSION", "received stop signal=%d", static_cast<int>(g_stop_signal));
    diag::log("INFO", "stopping: releasing overlay surface");
    // Release any synthetic finger before closing the input-reader devices.
    combat::stop_input();
    curtis_skins::disable();
    curtis_silent::shutdown();
    // Keep the crash handler active through teardown: an abort here must
    // produce a tombstone instead of being reported as a clean exit.
    vision_external_chams::shutdown();
    vision_aim_worker::shutdown();
    visuals::stop_async();
    registry_async::service().shutdown();
    recoil_writer_interlock::instance().request(recoil_writer_interlock::Owner::None);
    native_recoil::pause();
    native_peeker::pause();
    native_movement::pause();
    native_anti_aim::pause();
    triggerbot::pause();
    native_third_person::pause();
    memv2::engine().shutdown(); // join pending V2 scan before closing /proc fds
    // Close remote-memory handles and local input files; no game-side process
    // or service was created by this executable.
    if (proc::pm >= 0) { sys::close(proc::pm); proc::pm = -1; }
    if (proc::pm_write >= 0) { sys::close(proc::pm_write); proc::pm_write = -1; }
    proc::pid = -1;
    proc::lib = 0;
    memv2::engine().bind(-1, 0);
    vision::streaming::shutdown();
    ui::profile_async::shutdown();
    touch::shutdown();
    weapon_icon_draw::shutdown_atlas();
    preview::shutdown();
    shutdown();
    if (instance_lock >= 0) ::close(instance_lock);
    diag::log("SESSION", "overlay, input, remote handles and session worker stopped");
    diag::log("INFO", "stopped cleanly");
    diag::close_log();
    return 0;
}
