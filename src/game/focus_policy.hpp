#pragma once

// Pure focus classification and watchdog policy. This header has no Android
// dependencies so notification-shade transitions can be tested on a host PC.
#include <cstdint>
#include <cstring>

namespace al_focus {

enum class State : int {
    Unknown = 0,
    Game = 1,
    OtherApp = 2,
    SystemUi = 3,
    InputMethod = 4,
    GameDialog = 5,
};

inline bool contains(const char* s, const char* needle) {
    return s && std::strstr(s, needle) != nullptr;
}

inline bool is_system_ui(const char* value) {
    return contains(value, "com.android.systemui") ||
           contains(value, "com.miui.systemui") ||
           contains(value, "SystemUI") ||
           contains(value, "StatusBar") ||
           contains(value, "status_bar") ||
           contains(value, "NotificationShade") ||
           contains(value, "NotificationPanel") ||
           contains(value, "QuickSettings") ||
           contains(value, "ControlCenter") ||
           contains(value, "Keyguard");
}

inline bool is_input_method(const char* value) {
    // Android IME windows are temporary game UI, not a different app session.
    return contains(value, " InputMethod}") ||
           contains(value, " InputMethod ") ||
           contains(value, "InputMethodWindow") ||
           contains(value, "com.google.android.inputmethod") ||
           contains(value, "com.android.inputmethod") ||
           contains(value, "com.samsung.android.honeyboard") ||
           contains(value, "com.touchtype.swiftkey") ||
           contains(value, "com.swiftkey") ||
           contains(value, "com.baidu.input") ||
           contains(value, "com.sohu.inputmethod") ||
           contains(value, "ImeWindow") ||
           contains(value, "SoftInputWindow") ||
           contains(value, "LatinIME") ||
           contains(value, "Gboard");
}

// Interpret only active input-method visibility flags from dumpsys output.
// An installed IME service is not equivalent to an open keyboard.
struct ImeEvidence {
    bool shown_seen = false;
    bool shown = false;
    bool view_seen = false;
    bool view_shown = false;

    void accept(const char* line) {
        if (!line) return;
        if (const char* p = std::strstr(line, "mInputShown=")) {
            shown_seen = true;
            shown = std::strncmp(p + 12, "true", 4) == 0;
        }
        if (const char* p = std::strstr(line, "mIsInputViewShown=")) {
            view_seen = true;
            view_shown = std::strncmp(p + 18, "true", 4) == 0;
        }
    }
    bool visible() const {
        return view_seen ? view_shown : (shown_seen && shown);
    }
};

// A platform popup may own the focused Window without owning an Android app.
// Only use the still-focused game as evidence when the popup is unqualified;
// a window naming a different package must never inherit the game session.
inline bool is_unqualified_dialog(const char* value) {
    if (!value || contains(value, "com.") || contains(value, "org.")) return false;
    return contains(value, "PopupWindow") || contains(value, "DialogWindow") ||
           contains(value, "Dialog:");
}

inline State parse_window_value(const char* value) {
    if (!value || contains(value, "null")) return State::Unknown;
    if (is_system_ui(value)) return State::SystemUi;
    if (is_input_method(value)) return State::InputMethod;
    if (contains(value, "com.axlebolt.standoff2")) return State::Game;
    return State::OtherApp;
}

struct Evidence {
    State current = State::Unknown;
    State focused_app = State::Unknown;
    bool popup_window = false;

    void accept(const char* line) {
        if (!line) return;
        if (const char* pos = std::strstr(line, "mCurrentFocus=")) {
            const char* window = pos + sizeof("mCurrentFocus=") - 1;
            popup_window = is_unqualified_dialog(window);
            current = parse_window_value(window);
        } else if (const char* pos = std::strstr(line, "mFocusedApp=")) {
            focused_app = parse_window_value(pos + sizeof("mFocusedApp=") - 1);
        }
    }

    State state() const {
        // The notification shade owns mCurrentFocus while the game remains
        // the resumed app. It must never be mistaken for closing the game.
        if (current == State::SystemUi) return State::SystemUi;
        if (current == State::InputMethod) return State::InputMethod;
        if (current == State::Game) return State::Game;
        if (popup_window && focused_app == State::Game) return State::GameDialog;
        if (current == State::OtherApp) return State::OtherApp;
        return focused_app;
    }
};

struct Watchdog {
    bool observed_game = false;
    int64_t other_since_ms = -1;

    bool should_stop(State state, int64_t now_ms, int64_t timeout_ms = 7000) {
        if (state == State::Game) observed_game = true;
        // System UI and brief unknown focus are interruptions, not activity
        // closure. Only consecutive observations of an actual *other app*
        // can satisfy the 7-second window.
        if (state != State::OtherApp || !observed_game) {
            other_since_ms = -1;
            return false;
        }
        if (other_since_ms < 0) other_since_ms = now_ms;
        return now_ms - other_since_ms >= timeout_ms;
    }
};

// Tracks reversible activity interruptions without destroying the bound
// process. Only a validated Game state permits active input on resume.
enum class SessionEvent : unsigned char { None, Parked, Resumed };

struct SessionGate {
    Watchdog watchdog{};
    bool parked = false;

    SessionEvent observe(State state, int64_t now_ms) {
        const bool timeout = watchdog.should_stop(state, now_ms);
        if (parked && state == State::Game) {
            parked = false;
            return SessionEvent::Resumed;
        }
        if (!parked && timeout) {
            parked = true;
            return SessionEvent::Parked;
        }
        return SessionEvent::None;
    }
};

inline const char* name(State state) {
    switch (state) {
        case State::Game: return "game";
        case State::OtherApp: return "other-app";
        case State::SystemUi: return "system-ui";
        case State::InputMethod: return "game-keyboard";
        case State::GameDialog: return "game-dialog";
        default: return "unknown";
    }
}

} // namespace al_focus
