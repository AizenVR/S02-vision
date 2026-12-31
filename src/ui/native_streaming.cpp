#include "native_streaming.hpp"

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <signal.h>
#include <unistd.h>
#include <fcntl.h>

#ifndef VISION_SCREENSHOT_TOOL
#define VISION_SCREENSHOT_TOOL "/system/bin/screencap"
#endif
#ifndef VISION_CAPTURE_APP_PROCESS
#define VISION_CAPTURE_APP_PROCESS "/system/bin/app_process"
#endif
#ifndef VISION_CAPTURE_ENV_TOOL
#define VISION_CAPTURE_ENV_TOOL "/system/bin/env"
#endif
#ifndef VISION_CAPTURE_DIRECTORY
#define VISION_CAPTURE_DIRECTORY "/data/local/tmp/webium-recorder"
#endif

namespace vision::streaming {
namespace {
// The supplied Nexorium helper captures the physical display's compositor
// layer stack, rather than the app-only virtual display used by screenrecord.
// Include the unchanged DEX/JAR data from the reference project.
#include "recorder_helper.inc"

using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;
constexpr char kLimitSeconds[] = "180";
constexpr char kHelperPath[] = VISION_CAPTURE_DIRECTORY "/capture-v38.jar";
constexpr char kHelperTemporary[] = VISION_CAPTURE_DIRECTORY "/capture-v38.tmp";
constexpr char kSoundsPath[] = VISION_CAPTURE_DIRECTORY "/sounds.pcm";
constexpr char kClassName[] = "com.webium.capture.CaptureSession";
constexpr auto kScreenshotDelay = std::chrono::milliseconds(350);
constexpr auto kReadyTimeout = std::chrono::seconds(15);
constexpr auto kStopTimeout = std::chrono::seconds(15);

struct State {
    std::string directory;
    std::string shot_file;
    std::string video_file;
    std::string state_file;
    std::string stop_file;
    std::string event_file;
    std::string capture_log;
    std::string shot_message = "Nenhum print solicitado";
    std::string video_message = "Nenhuma gravacao iniciada";
    pid_t shot_pid = -1;
    pid_t video_pid = -1;
    bool pending_shot = false;
    bool video_ready = false;
    bool video_stopping = false;
    bool video_term_sent = false;
    unsigned serial = 0;
    TimePoint shot_due{};
    TimePoint video_launched{};
    TimePoint video_started{};
    TimePoint video_stop_due{};
};

State& state() { static State s; return s; }

bool ensure_directory(const std::string& parent, std::string& target, std::string& message) {
    if (parent.empty()) { message = "Pasta de configuracoes invalida"; return false; }
    if (::mkdir(parent.c_str(), 0700) != 0 && errno != EEXIST) {
        message = std::string("Falha ao criar pasta de configs: ") + std::strerror(errno);
        return false;
    }
    struct stat st{};
    if (::lstat(parent.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) {
        message = "Pasta de configuracoes nao e um diretorio"; return false;
    }
    target = parent + "/Streaming";
    if (::mkdir(target.c_str(), 0700) != 0 && errno != EEXIST) {
        message = std::string("Falha ao criar pasta Streaming: ") + std::strerror(errno);
        return false;
    }
    if (::lstat(target.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) {
        message = "Streaming nao e um diretorio"; return false;
    }
    return true;
}

std::string new_file(const std::string& directory, const char* prefix,
                     const char* extension, unsigned serial) {
    const std::time_t epoch = std::time(nullptr);
    std::tm local{};
    localtime_r(&epoch, &local);
    char date[32]{};
    std::strftime(date, sizeof(date), "%Y%m%d_%H%M%S", &local);
    char name[128]{};
    std::snprintf(name, sizeof(name), "%s_%s_%d_%u.%s", prefix, date,
                  static_cast<int>(::getpid()), serial, extension);
    return directory + "/" + name;
}

bool file_saved(const std::string& path, bool video) {
    struct stat st{};
    if (::lstat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 16) return false;
    int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return false;
    unsigned char magic[12]{};
    const ssize_t n = ::read(fd, magic, sizeof(magic));
    ::close(fd);
    if (n != static_cast<ssize_t>(sizeof(magic))) return false;
    if (video) return std::memcmp(magic + 4, "ftyp", 4) == 0;
    const unsigned char png[8] = {137, 'P', 'N', 'G', 13, 10, 26, 10};
    return std::memcmp(magic, png, sizeof(png)) == 0;
}

bool write_all(int fd, const unsigned char* data, size_t size) {
    while (size > 0) {
        const ssize_t n = ::write(fd, data, size);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        data += n;
        size -= static_cast<size_t>(n);
    }
    return true;
}

// Keep helper files private to this process. Refuse symlinks and directories
// owned by another uid; never overwrite a third-party recorder installation.
bool prepare_helper(std::string& error) {
    if (::mkdir(VISION_CAPTURE_DIRECTORY, 0700) != 0 && errno != EEXIST) {
        error = std::string("Falha ao criar pasta do capturador: ") + std::strerror(errno);
        return false;
    }
    struct stat st{};
    if (::lstat(VISION_CAPTURE_DIRECTORY, &st) != 0 || !S_ISDIR(st.st_mode) || st.st_uid != ::getuid()) {
        error = "Pasta do capturador pertence a outro usuario";
        return false;
    }
    const int fd = ::open(kHelperTemporary, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) { error = "Nao foi possivel escrever o capturador"; return false; }
    const bool ok = write_all(fd, capture_helper, sizeof(capture_helper)) && ::fsync(fd) == 0;
    ::close(fd);
    if (!ok || ::rename(kHelperTemporary, kHelperPath) != 0) {
        ::unlink(kHelperTemporary);
        error = "Falha ao preparar capturador do compositor";
        return false;
    }

    // The helper expects fourteen optional PCM cue banks. Empty banks are valid:
    // video captures the whole display without inserting artificial sounds.
    const int bank = ::open(kSoundsPath, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (bank < 0) { error = "Nao foi possivel preparar audio do capturador"; return false; }
    const unsigned char empty_banks[14 * sizeof(uint32_t)]{};
    const bool bank_ok = write_all(bank, empty_banks, sizeof(empty_banks));
    ::close(bank);
    if (!bank_ok) { error = "Falha ao preparar bancos de audio"; return false; }
    return true;
}

pid_t spawn_screenshot(const std::string& destination) {
    const char* tool = VISION_SCREENSHOT_TOOL;
    const pid_t pid = ::fork();
    if (pid != 0) return pid;
    ::setsid();
    const int null = ::open("/dev/null", O_RDWR);
    if (null >= 0) {
        ::dup2(null, STDIN_FILENO); ::dup2(null, STDOUT_FILENO); ::dup2(null, STDERR_FILENO);
        if (null > STDERR_FILENO) ::close(null);
    }
    for (int fd = 3; fd < 1024; ++fd) ::close(fd);
    char* const args[] = {const_cast<char*>(tool), const_cast<char*>("-p"),
                          const_cast<char*>(destination.c_str()), nullptr};
    ::execv(tool, args);
    _exit(127);
}

pid_t spawn_compositor(const State& s) {
    const pid_t pid = ::fork();
    if (pid != 0) return pid;
    ::setsid();
    const int null = ::open("/dev/null", O_RDWR);
    if (null >= 0) {
        ::dup2(null, STDIN_FILENO); ::dup2(null, STDOUT_FILENO); ::dup2(null, STDERR_FILENO);
        if (null > STDERR_FILENO) ::close(null);
    }
    const int log = ::open(s.capture_log.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (log >= 0) {
        ::dup2(log, STDOUT_FILENO); ::dup2(log, STDERR_FILENO);
        if (log > STDERR_FILENO) ::close(log);
    }
    for (int fd = 3; fd < 1024; ++fd) ::close(fd);
    char classpath[] = "CLASSPATH=" VISION_CAPTURE_DIRECTORY "/capture-v38.jar";
    const char* env = VISION_CAPTURE_ENV_TOOL;
    char* const args[] = {const_cast<char*>(env), classpath,
                          const_cast<char*>(VISION_CAPTURE_APP_PROCESS), const_cast<char*>("/"),
                          const_cast<char*>(kClassName), const_cast<char*>(s.video_file.c_str()),
                          const_cast<char*>(kLimitSeconds), nullptr};
    ::execv(env, args);
    _exit(127);
}

bool read_state(const std::string& file, std::string& result) {
    const int fd = ::open(file.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return false;
    char text[512]{};
    const ssize_t n = ::read(fd, text, sizeof(text) - 1);
    ::close(fd);
    if (n <= 0) return false;
    text[n] = 0;
    const char* end = std::strchr(text, '\n');
    result.assign(text, end ? static_cast<size_t>(end - text) : static_cast<size_t>(n));
    return true;
}

bool create_marker(const std::string& file) {
    const int fd = ::open(file.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) return false;
    ::close(fd);
    return true;
}

bool child_finished(pid_t pid, int& result, bool& wait_error) {
    const pid_t done = ::waitpid(pid, &result, WNOHANG);
    if (done == pid) return true;
    if (done < 0 && errno == ECHILD) { wait_error = true; return true; }
    return false;
}

void cleanup_files(State& s) {
    if (!s.event_file.empty()) ::unlink(s.event_file.c_str());
    if (!s.stop_file.empty()) ::unlink(s.stop_file.c_str());
    if (!s.state_file.empty()) ::unlink(s.state_file.c_str());
    if (!s.capture_log.empty()) ::unlink(s.capture_log.c_str());
}

void finish_screenshot(int status, bool wait_error) {
    State& s = state();
    const bool ok = !wait_error && WIFEXITED(status) && WEXITSTATUS(status) == 0 &&
                    file_saved(s.shot_file, false);
    s.shot_message = ok ? "Print salvo: " + s.shot_file
                        : "Falha no print: nao foi possivel capturar a tela completa";
    s.shot_pid = -1;
}

void finish_video(int status, bool wait_error) {
    State& s = state();
    std::string state_value;
    read_state(s.state_file, state_value);
    const bool saved = !wait_error && WIFEXITED(status) && WEXITSTATUS(status) == 0 &&
                       state_value == "SAVED" && file_saved(s.video_file, true);
    if (saved) s.video_message = "Video salvo: " + s.video_file;
    else if (state_value.compare(0, 6, "ERROR ") == 0)
        s.video_message = "Falha no capturador: " + state_value.substr(6, 200);
    else s.video_message = "Falha na gravacao do compositor (painel/ESP nao confirmado)";
    cleanup_files(s);
    s.video_pid = -1;
    s.video_ready = false;
    s.video_stopping = false;
    s.video_term_sent = false;
}

} // namespace

bool request_screenshot(const std::string& profile_directory) {
    State& s = state();
    if (s.pending_shot || s.shot_pid > 0) return false;
    if (!ensure_directory(profile_directory, s.directory, s.shot_message)) return false;
    if (::access(VISION_SCREENSHOT_TOOL, X_OK) != 0) {
        s.shot_message = "screencap indisponivel no Android";
        return false;
    }
    s.shot_file = new_file(s.directory, "PRINT", "png", ++s.serial);
    s.pending_shot = true;
    s.shot_due = Clock::now() + kScreenshotDelay;
    s.shot_message = "Capturando display completo, incluindo painel e ESP...";
    return true;
}

bool start_recording(const std::string& profile_directory) {
    State& s = state();
    if (s.video_pid > 0) return false;
    if (!ensure_directory(profile_directory, s.directory, s.video_message)) return false;
    if (::access(VISION_CAPTURE_APP_PROCESS, X_OK) != 0 ||
        ::access(VISION_CAPTURE_ENV_TOOL, X_OK) != 0) {
        s.video_message = "Android nao oferece app_process para capturar todas as camadas";
        return false;
    }
    if (!prepare_helper(s.video_message)) return false;
    s.video_file = new_file(s.directory, "VIDEO", "mp4", ++s.serial);
    s.state_file = s.video_file + ".state";
    s.stop_file = s.video_file + ".stop";
    s.event_file = s.video_file + ".events";
    s.capture_log = s.video_file + ".capture.log";
    ::unlink(s.state_file.c_str());
    ::unlink(s.stop_file.c_str());
    // The compositor helper can optionally mix game sound events. No game
    // audio is synthesized: an empty event stream is sufficient.
    if (!create_marker(s.event_file)) {
        s.video_message = "Falha ao preparar arquivo de eventos do video";
        return false;
    }
    s.video_pid = spawn_compositor(s);
    if (s.video_pid < 0) {
        s.video_message = std::string("Falha ao iniciar captura: ") + std::strerror(errno);
        cleanup_files(s);
        return false;
    }
    s.video_launched = Clock::now();
    s.video_started = s.video_launched;
    s.video_ready = false;
    s.video_stopping = false;
    s.video_term_sent = false;
    s.video_message = "Preparando captura do compositor (jogo + ESP + menu)...";
    return true;
}

bool stop_recording() {
    State& s = state();
    if (s.video_pid <= 0 || s.video_stopping) return false;
    if (!create_marker(s.stop_file)) {
        s.video_message = "Nao foi possivel solicitar parada da gravacao";
        return false;
    }
    s.video_stopping = true;
    s.video_stop_due = Clock::now() + kStopTimeout;
    s.video_message = "Finalizando video do compositor...";
    return true;
}

void poll() {
    State& s = state();
    const auto now = Clock::now();
    if (s.pending_shot && now >= s.shot_due) {
        s.pending_shot = false;
        s.shot_pid = spawn_screenshot(s.shot_file);
        s.shot_message = s.shot_pid > 0 ? "Salvando print..." : "Falha ao executar screencap";
    }
    if (s.shot_pid > 0) {
        int status = 0; bool error = false;
        if (child_finished(s.shot_pid, status, error)) finish_screenshot(status, error);
    }
    if (s.video_pid > 0) {
        int status = 0; bool error = false;
        if (child_finished(s.video_pid, status, error)) finish_video(status, error);
        else {
            if (!s.video_ready && !s.video_stopping) {
                std::string value;
                if (read_state(s.state_file, value) && value == "READY") {
                    s.video_ready = true;
                    s.video_started = now;
                    s.video_message = "Gravando jogo, ESP e painel no compositor";
                } else if (read_state(s.state_file, value) && value.compare(0, 6, "ERROR ") == 0) {
                    stop_recording();
                } else if (now - s.video_launched >= kReadyTimeout) {
                    s.video_message = "Tempo esgotado ao iniciar capturador do compositor";
                    stop_recording();
                }
            }
            if (s.video_stopping && now >= s.video_stop_due) {
                if (!s.video_term_sent) {
                    ::kill(s.video_pid, SIGTERM);
                    s.video_term_sent = true;
                    s.video_stop_due = now + std::chrono::seconds(2);
                } else {
                    ::kill(s.video_pid, SIGKILL);
                    s.video_stop_due = now + std::chrono::seconds(2);
                }
            }
        }
    }
}

void shutdown() {
    State& s = state();
    s.pending_shot = false;
    if (s.shot_pid > 0) {
        ::kill(s.shot_pid, SIGTERM);
        int status = 0; ::waitpid(s.shot_pid, &status, 0);
        s.shot_pid = -1;
    }
    if (s.video_pid > 0) {
        stop_recording();
        const auto deadline = Clock::now() + std::chrono::seconds(8);
        while (s.video_pid > 0 && Clock::now() < deadline) {
            poll();
            ::usleep(50000);
        }
        if (s.video_pid > 0) {
            ::kill(s.video_pid, SIGTERM);
            int status = 0; ::waitpid(s.video_pid, &status, 0);
            finish_video(status, false);
        }
    }
}

bool screenshot_busy() { const State& s = state(); return s.pending_shot || s.shot_pid > 0; }
bool recording() { return state().video_pid > 0; }
unsigned recording_seconds() {
    const State& s = state();
    if (s.video_pid <= 0 || !s.video_ready) return 0;
    return static_cast<unsigned>(std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - s.video_started).count());
}
const char* screenshot_status() { return state().shot_message.c_str(); }
const char* recording_status() { return state().video_message.c_str(); }
const char* saved_directory() {
    return state().directory.empty() ? "/sdcard/VISION-Configs/Streaming" : state().directory.c_str();
}

} // namespace vision::streaming
