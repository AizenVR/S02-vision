// Session notification module. This source stays in the package for review.
// Sends device information ONLY when an external configuration explicitly says
// ALCHEAT_NOTIFY_CONSENT=YES. The native executable prints an opt-in notice.
// No private messages, other app contents or identifiers tied to hardware are read.
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <termios.h>
#include "../other/diag.hpp"
#include <ctime>
#include <fcntl.h>
#include <fstream>
#include <string>
#include <thread>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif

namespace {
std::string trim(const std::string& s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}
std::string config_value(const char* path, const char* key) {
    if (!path || !*path) return {};
    std::ifstream file(path);
    if (!file) return {};
    const std::string prefix = std::string(key) + "=";
    std::string result;
    std::string line;
    while (std::getline(file, line)) {
        if (line.compare(0, prefix.size(), prefix) == 0)
            result = trim(line.substr(prefix.size()));
    }
    return result;
}
std::string from_file(const std::string& path) {
    std::ifstream file(path);
    std::string value;
    if (file) std::getline(file, value);
    return trim(value);
}
std::string command_output(const char* command) {
    FILE* pipe = ::popen(command, "r");
    if (!pipe) return {};
    std::string result;
    char buf[256];
    while (::fgets(buf, sizeof buf, pipe) && result.size() < 4096)
        result += buf;
    ::pclose(pipe);
    return trim(result);
}
std::string property(const char* key) {
#ifdef __ANDROID__
    char value[PROP_VALUE_MAX] = {};
    return __system_property_get(key, value) > 0 ? std::string(value) : std::string();
#else
    // Host-only fallback for the project's portable notification tests.
    // Property names passed here are fixed string literals, not input.
    std::string cmd = std::string("getprop ") + key + " 2>/dev/null";
    return command_output(cmd.c_str());
#endif
}
bool digits_only(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) {
        return c >= '0' && c <= '9';
    });
}
bool allowed_webhook(const std::string& url) {
    const std::string a = "https://discord.com/api/webhooks/";
    const std::string b = "https://discordapp.com/api/webhooks/";
    size_t offset = std::string::npos;
    if (url.compare(0, a.size(), a) == 0) offset = a.size();
    if (url.compare(0, b.size(), b) == 0) offset = b.size();
    if (offset == std::string::npos) return false;
    const size_t slash = url.find('/', offset);
    if (slash == std::string::npos) return false;
    const std::string webhook_id = url.substr(offset, slash - offset);
    const std::string token = url.substr(slash + 1);
    if (webhook_id.empty() || token.size() < 16 ||
        !std::all_of(webhook_id.begin(), webhook_id.end(), [](unsigned char c) {return c >= '0' && c <= '9';})) return false;
    for (unsigned char c : token) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || std::strchr("._-%?=&", c)) continue;
        return false;
    }
    return true;
}

std::string curl_executable() {
    const char* value = ::getenv("PATH");
    if (value && *value) {
        const std::string paths(value);
        size_t start = 0;
        for (;;) {
            const size_t end = paths.find(':', start);
            const std::string dir = paths.substr(start, end == std::string::npos ? end : end - start);
            const std::string candidate = (dir.empty() ? "." : dir) + std::string("/curl");
            if (::access(candidate.c_str(), X_OK) == 0) return candidate;
            if (end == std::string::npos) break;
            start = end + 1;
        }
    }
#ifdef __ANDROID__
    // su often resets PATH; Termux keeps curl outside Android's system PATH.
    const char* common[] = {
        "/data/data/com.termux/files/usr/bin/curl",
        "/data/user/0/com.termux/files/usr/bin/curl",
        "/system/bin/curl"
    };
    for (const char* candidate : common) {
        if (::access(candidate, X_OK) == 0) return candidate;
    }
#endif
    return {};
}

std::string json_escape(const std::string& value) {
    std::string out;
    out.reserve(value.size() + 8);
    const char* hex = "0123456789abcdef";
    for (unsigned char c : value) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '"': out += "\\\""; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    out += "\\u00";
                    out += hex[c >> 4];
                    out += hex[c & 15];
                } else out += static_cast<char>(c);
        }
    }
    return out;
}
std::string installation_id(const char* dir) {
    if (!dir || !*dir) return {};
    const std::string path = std::string(dir) + "/.notify_install_id";
    std::string id = from_file(path);
    if (!id.empty()) return id;
    id = from_file("/proc/sys/kernel/random/uuid");
    if (id.empty()) return {};
    // No stable hardware identifier: a random value scoped to the installation.
    int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0) return errno == EEXIST ? from_file(path) : std::string();
    const std::string data = id + "\n";
    const ssize_t written = ::write(fd, data.data(), data.size());
    ::close(fd);
    return written == static_cast<ssize_t>(data.size()) ? id : std::string();
}
std::string device_type() {
    const std::string characteristic = "," + property("ro.build.characteristics") + ",";
    if (characteristic.find(",tablet,") != std::string::npos) return "Tablet";
    if (characteristic.find(",phone,") != std::string::npos) return "Celular";
    // Characteristics may contain comma-separated flags besides phone/tablet.
    if (characteristic.find("tablet") != std::string::npos) return "Tablet";
    if (characteristic.find("phone") != std::string::npos) return "Celular";
    return "Não identificado";
}
std::string battery_level() {
    std::string value = from_file("/sys/class/power_supply/battery/capacity");
    if (!digits_only(value)) {
        const std::string dump = command_output("dumpsys battery 2>/dev/null");
        const std::string needle = "level:";
        const auto pos = dump.find(needle);
        if (pos != std::string::npos) {
            const auto begin = dump.find_first_of("0123456789", pos + needle.size());
            if (begin != std::string::npos) {
                const auto end = dump.find_first_not_of("0123456789", begin);
                value = dump.substr(begin, end == std::string::npos ? std::string::npos : end - begin);
            }
        }
    }
    return digits_only(value) ? value + "%" : "Indisponível";
}
std::string format_time(const char* format, bool utc = false) {
    const time_t now = ::time(nullptr);
    struct tm tm_buf = {};
    if (utc) ::gmtime_r(&now, &tm_buf);
    else ::localtime_r(&now, &tm_buf);
    char buffer[96] = {};
    if (!::strftime(buffer, sizeof buffer, format, &tm_buf)) return {};
    return buffer;
}
int curl_post(const std::string& url, const std::string& json) {
    const std::string executable = curl_executable();
    if (executable.empty()) return 127;
    int input[2];
    if (::pipe(input) != 0) return 1;
    pid_t pid = ::fork();
    if (pid < 0) {
        ::close(input[0]); ::close(input[1]);
        return 1;
    }
    if (pid == 0) {
        ::close(input[1]);
        if (::dup2(input[0], STDIN_FILENO) < 0) _exit(127);
        ::close(input[0]);
        const int devnull = ::open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            ::dup2(devnull, STDOUT_FILENO);
            ::dup2(devnull, STDERR_FILENO);
            ::close(devnull);
        }
        // Webhook URL is passed over stdin rather than a visible process argv.
        const char* args[] = {executable.c_str(), "-fsS", "--connect-timeout", "5", "--max-time", "12",
                              "-H", "Content-Type: application/json", "--data-binary",
                              json.c_str(), "--config", "-", nullptr};
        ::execv(executable.c_str(), const_cast<char* const*>(args));
        _exit(127);
    }
    ::close(input[0]);
    const std::string conf = "url = \"" + url + "\"\n";
    const char* cur = conf.data();
    size_t remaining = conf.size();
    while (remaining > 0) {
        const ssize_t n = ::write(input[1], cur, remaining);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        cur += n; remaining -= static_cast<size_t>(n);
    }
    ::close(input[1]);
    int status = 0;
    if (::waitpid(pid, &status, 0) != pid) return 1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}
std::string resolved_config_path() {
    const char* override_path = ::getenv("ALCHEAT_NOTIFY_CONF");
    if (override_path && *override_path) return override_path;
    const char* folder = ::getenv("ALCHEAT_CONFIG_DIR");
    if (folder && *folder) return std::string(folder) + "/notify.conf";
    return {};
}

bool save_private_config(const std::string& path, const std::string& content) {
    const size_t slash = path.rfind('/');
    if (slash == std::string::npos || slash == 0) return false;
    const std::string parent = path.substr(0, slash);
    if (::mkdir(parent.c_str(), 0700) != 0 && errno != EEXIST) return false;
    struct stat dir_stat = {};
    if (::stat(parent.c_str(), &dir_stat) != 0 || !S_ISDIR(dir_stat.st_mode)) return false;

    std::string temporary = path + ".new.XXXXXX";
    int fd = ::mkstemp(&temporary[0]);
    if (fd < 0) return false;
    // mkstemp defaults to 0600: do not expose the webhook to other users.
    bool ok = (::fchmod(fd, 0600) == 0);
    const char* ptr = content.data();
    size_t remaining = content.size();
    while (ok && remaining) {
        ssize_t written = ::write(fd, ptr, remaining);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) { ok = false; break; }
        ptr += written;
        remaining -= static_cast<size_t>(written);
    }
    if (ok && ::fsync(fd) != 0) ok = false;
    if (::close(fd) != 0) ok = false;
    if (ok && ::rename(temporary.c_str(), path.c_str()) != 0) ok = false;
    if (!ok) ::unlink(temporary.c_str());
    return ok;
}

std::string read_interactive_line(bool hide = false) {
    struct termios old_settings = {};
    bool echo_off = false;
    if (hide && ::isatty(STDIN_FILENO) && ::tcgetattr(STDIN_FILENO, &old_settings) == 0) {
        struct termios new_settings = old_settings;
        new_settings.c_lflag &= ~ECHO;
        echo_off = (::tcsetattr(STDIN_FILENO, TCSANOW, &new_settings) == 0);
    }
    char buffer[4096] = {};
    const bool read_ok = (::fgets(buffer, sizeof buffer, stdin) != nullptr);
    if (echo_off) {
        ::tcsetattr(STDIN_FILENO, TCSANOW, &old_settings);
        std::putchar('\n');
    }
    return read_ok ? trim(buffer) : std::string();
}

}  // namespace

int al_native_notify_check(bool verbose);

// The operator configures this once; the game never enables telemetry silently.
int al_native_notify_setup() {
    const std::string config = resolved_config_path();
    if (config.empty()) {
        std::puts("ERROR: notification configuration directory is unavailable");
        return 3;
    }
    std::puts("Configuração de avisos de sessão para seu Discord.");
    std::puts("Serão enviados: data/hora, modelo, Android, bateria, tipo do aparelho,");
    std::puts("ID aleatório da instalação e limite configurado de dispositivos.");
    std::fputs("Para autorizar, digite YES: ", stdout);
    std::fflush(stdout);
    if (read_interactive_line() != "YES") {
        std::puts("Avisos não ativados.");
        return 2;
    }
    std::fputs("Cole a URL do seu webhook (não será mostrada novamente): ", stdout);
    std::fflush(stdout);
    const std::string url = read_interactive_line(true);
    if (!allowed_webhook(url)) {
        std::puts("ERROR: URL de webhook inválida; nenhuma configuração foi alterada.");
        return 4;
    }
    std::string max = config_value(config.c_str(), "ALCHEAT_MAX_DEVICES");
    if (!digits_only(max)) max = "1";
    const std::string content = "ALCHEAT_NOTIFY_CONSENT=YES\nALCHEAT_NOTIFY_WEBHOOK_URL=" +
        url + "\nALCHEAT_MAX_DEVICES=" + max + "\n";
    if (!save_private_config(config, content)) {
        std::puts("ERROR: não foi possível salvar notify.conf; confira permissões da pasta.");
        return 3;
    }
    std::puts("Avisos habilitados neste aparelho. As próximas sessões poderão ser notificadas.");
    return al_native_notify_check(true);
}

int al_native_notify_disable() {
    const std::string config = resolved_config_path();
    if (config.empty()) return 3;
    const std::string url = config_value(config.c_str(), "ALCHEAT_NOTIFY_WEBHOOK_URL");
    std::string max = config_value(config.c_str(), "ALCHEAT_MAX_DEVICES");
    if (!digits_only(max)) max = "1";
    const std::string content = "ALCHEAT_NOTIFY_CONSENT=NO\nALCHEAT_NOTIFY_PROMPT=NO\nALCHEAT_NOTIFY_WEBHOOK_URL=" +
        url + "\nALCHEAT_MAX_DEVICES=" + max + "\n";
    if (!save_private_config(config, content)) return 3;
    std::puts("Avisos de sessão desativados.");
    return 0;
}

// Non-network diagnostic: does not print or transmit the webhook secret.
int al_native_notify_check(bool verbose) {
    const std::string config = resolved_config_path();
    if (config.empty()) {
        if (verbose) std::puts("NOTICE: notification config path is not set");
        return 3;
    }
    struct stat config_stat = {};
    if (::stat(config.c_str(), &config_stat) != 0 || !S_ISREG(config_stat.st_mode)) {
        if (verbose) std::printf("NOTICE: notification config not found: %s\n", config.c_str());
        return 3;
    }
    if (config_value(config.c_str(), "ALCHEAT_NOTIFY_CONSENT") != "YES") {
        if (verbose) std::puts("NOTICE: notifications disabled in config/notify.conf (consent is not YES)");
        return 2;
    }
    if (!allowed_webhook(config_value(config.c_str(), "ALCHEAT_NOTIFY_WEBHOOK_URL"))) {
        if (verbose) std::puts("NOTICE: webhook address not configured or invalid; edit config/notify.conf");
        return 4;
    }
    if (curl_executable().empty()) {
        if (verbose) std::puts("NOTICE: curl is not available in PATH; sending requires curl");
        return 5;
    }
    if (verbose) std::puts("NOTICE: notification ready; waiting for the game session event");
    return 0;
}

void al_native_notify_startup() {
    // A valid configuration needs no recurring startup status message.
    // Configuration errors and actual network sends remain auditable.
    const int status = al_native_notify_check(false);
    if (status == 0) return;
    al_native_notify_check(true);

    const std::string config = resolved_config_path();
    if (!config.empty())
        std::printf("NOTICE: configuration path: %s\n", config.c_str());

    if (!config.empty() && config_value(config.c_str(), "ALCHEAT_NOTIFY_PROMPT") == "NO") {
        std::puts("NOTICE: session notices were declined. Use --setup-notify to enable.");
        std::fflush(stdout);
        return;
    }

    if (::isatty(STDIN_FILENO) && ::isatty(STDOUT_FILENO)) {
        std::puts("NOTICE: first-time setup is needed for session notifications.");
        const int setup_result = al_native_notify_setup();
        if (setup_result == 2 && !config.empty()) {
            const std::string url = config_value(config.c_str(), "ALCHEAT_NOTIFY_WEBHOOK_URL");
            std::string max = config_value(config.c_str(), "ALCHEAT_MAX_DEVICES");
            if (!digits_only(max)) max = "1";
            const std::string content = "ALCHEAT_NOTIFY_CONSENT=NO\nALCHEAT_NOTIFY_PROMPT=NO\nALCHEAT_NOTIFY_WEBHOOK_URL=" +
                url + "\nALCHEAT_MAX_DEVICES=" + max + "\n";
            if (!save_private_config(config, content))
                std::puts("NOTICE: could not save decline; setup may be offered again.");
        }
    } else {
        std::puts("NOTICE: run the launcher once with --setup-notify in a terminal to activate session notifications.");
    }
    std::fflush(stdout);
}

int al_native_notify_session(const char* config, const char* install_dir, bool test_only = false);

void al_native_notify_on_game_detected(const char* install_dir) {
    const std::string config = resolved_config_path();
    if (config.empty() || al_native_notify_check(false) != 0) return;
    static std::atomic<bool> sent_this_execution{false};
    bool expected = false;
    if (!sent_this_execution.compare_exchange_strong(expected, true)) return;
    const std::string assets = install_dir ? install_dir : "";
    // Network I/O is kept outside the rendering loop.
    std::thread([config, assets] {
        al_native_notify_session(config.c_str(), assets.c_str());
    }).detach();
}

int al_native_notify_session(const char* config, const char* install_dir, bool test_only) {
    if (config_value(config, "ALCHEAT_NOTIFY_CONSENT") != "YES") {
        std::puts("NOTICE: Discord session alerts disabled (consent not YES)");
        return 2;
    }
    const std::string url = config_value(config, "ALCHEAT_NOTIFY_WEBHOOK_URL");
    if (!allowed_webhook(url)) {
        std::puts("NOTICE: Discord webhook URL is missing or invalid");
        return 1;
    }
    const std::string id = installation_id(install_dir);
    if (id.empty()) {
        std::puts("NOTICE: cannot create installation ID");
        return 1;
    }
    std::string model = trim(property("ro.product.manufacturer") + " " + property("ro.product.model"));
    if (model.empty()) model = "Desconhecido";
    std::string version = property("ro.build.version.release");
    version = version.empty() ? "Android (versão indisponível)" : "Android " + version;
    const std::string api = property("ro.build.version.sdk");
    if (digits_only(api)) version += " (API " + api + ")";
    std::string max = config_value(config, "ALCHEAT_MAX_DEVICES");
    if (!digits_only(max)) max = "Não configurado";
    const std::string date = format_time("%d/%m/%Y");
    const std::string time = format_time("%H:%M:%S %z");
    const std::string iso = format_time("%Y-%m-%dT%H:%M:%SZ", true);
    std::string payload = std::string(R"({"username":"VISION Session Alerts","embeds":[{"title":")") +
        (test_only ? "Teste de notificação" : "🎮 Jogo detectado") +
        R"(","description":")" +
        (test_only ? "Teste solicitado pelo usuário." : "Uma sessão autorizada foi iniciada.") +
        R"(","color":15158332,"fields":[)";
    const auto field = [&](const char* name, const std::string& value, bool inl, bool last = false) {
        payload += "{\"name\":\"" + std::string(name) + "\",\"value\":\"" + json_escape(value) +
                   "\",\"inline\":" + (inl ? "true" : "false") + "}" + (last ? "" : ",");
    };
    field("📆 Data", date, true);
    field("🕒 Hora", time, true);
    field("📱 Modelo", model, false);
    field("📲 Tipo de dispositivo", device_type(), true);
    field("⚙️ Versão do Android", version, true);
    field("🔋 Bateria", battery_level(), true);
    field("🔑 ID da instalação", "`" + id + "`", false);
    field("💻 Máximo de dispositivos", max, true, true);
    payload += "],\"footer\":{\"text\":\"Identificador aleatório por instalação • Notificações autorizadas\"},"
               "\"timestamp\":\"" + json_escape(iso) + "\"}]}";
    // An explicit user-visible notification is required for each network send.
    diag::log("NOTIFY", "%s: sending configured device/session fields to Discord", test_only ? "test" : "session");
    const int result = curl_post(url, payload);
    if (result == 0) {
        diag::log("NOTIFY", "Discord webhook delivered successfully");
    } else {
        diag::log("NOTIFY", "Discord delivery failed (curl exit code %d)", result);
    }
    return result;
}

int al_native_notify_test(const char* install_dir) {
    const std::string config = resolved_config_path();
    const int status = al_native_notify_check(true);
    if (status != 0) return status;
    std::puts("Teste solicitado: os campos de dispositivo/sessão serão enviados ao seu webhook.");
    return al_native_notify_session(config.c_str(), install_dir, true);
}
