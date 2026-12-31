
// ================================================================================
// @project     ImGui Source
// @bot         t.me/imguisource_bot
// @channel_1   t.me/ImGui_Source_FIXNEY (ImGui Source)
// @channel_2   t.me/il2cpp_src (shit src 🧨)
// ================================================================================

#include "Android_draw/draw.h"
#include "fonts/esp/esp.h"
#include <chrono>

EGLDisplay display = EGL_NO_DISPLAY;
EGLConfig config;
EGLSurface surface = EGL_NO_SURFACE;
EGLContext context = EGL_NO_CONTEXT;

ANativeWindow *native_window;
ImFont* fontBold;
ImFont* fontMedium;
ImFont* fontDesc;
ImFont* espFont;

int native_window_screen_x = 0;
int native_window_screen_y = 0;
android::ANativeWindowCreator::DisplayInfo displayInfo{0};
uint32_t orientation = 0;
bool g_Initialized = false;
ImGuiWindow *g_window = nullptr;

bool initGUI_draw(uint32_t _screen_x, uint32_t _screen_y, bool log) {
    orientation = displayInfo.orientation;

    if (!init_egl(_screen_x, _screen_y, log)) {
        shutdown();
        return false;
    }

    if (!ImGui_init()) {
        shutdown();
        return false;
    }

    return true;
}

bool init_egl(uint32_t _screen_x, uint32_t _screen_y, bool log) {
    ::native_window = android::ANativeWindowCreator::Create("Overlay", _screen_x, _screen_y, false);
    if (!native_window) return false;
    ANativeWindow_acquire(native_window);
    display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (display == EGL_NO_DISPLAY) {
        return false;
    }

    if (eglInitialize(display, 0, 0) != EGL_TRUE) {
        return false;
    }

    EGLint num_config = 0;
    // The 2D transparent overlay never uses depth or stencil. Prefer an
    // explicit RGBA8888 surface without those costly buffers; retain the
    // previous configuration as a fallback for unusual vendor EGL drivers.
    const EGLint attribList[] = {
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
        EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 0, EGL_STENCIL_SIZE, 0,
        EGL_NONE
    };
    const EGLint compatibilityAttribs[] = {
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_BLUE_SIZE, 5, EGL_GREEN_SIZE, 6, EGL_RED_SIZE, 5,
        EGL_BUFFER_SIZE, 32, EGL_DEPTH_SIZE, 16, EGL_STENCIL_SIZE, 8,
        EGL_NONE
    };
    const EGLint attrib_list[] = {
        EGL_CONTEXT_CLIENT_VERSION,
        3,
        EGL_NONE
    };

    if (eglChooseConfig(display, attribList, &config, 1, &num_config) != EGL_TRUE ||
        num_config == 0) {
        num_config = 0;
        if (eglChooseConfig(display, compatibilityAttribs, &config, 1, &num_config) != EGL_TRUE ||
            num_config == 0) return false;
    }

    EGLint egl_format;
    eglGetConfigAttrib(display, config, EGL_NATIVE_VISUAL_ID, &egl_format);
    ANativeWindow_setBuffersGeometry(native_window, 0, 0, egl_format);
    context = eglCreateContext(display, config, EGL_NO_CONTEXT, attrib_list);
    if (context == EGL_NO_CONTEXT) {
        return false;
    }

    surface = eglCreateWindowSurface(display, config, native_window, nullptr);
    if (surface == EGL_NO_SURFACE) {
        return false;
    }

    if (!eglMakeCurrent(display, surface, surface, context)) {
        return false;
    }

    return true;
}

void screen_config() {
    displayInfo = android::ANativeWindowCreator::GetDisplayInfo();
}

bool ImGui_init() {
    if (g_Initialized) {
        return true;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGui_ImplAndroid_Init(native_window);
    ImGui_ImplOpenGL3_Init("#version 300 es");

    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = NULL;

    // Use the Android system sans-serif font. No font file is bundled.
    // Extra punctuation covers curly quotes and em dashes in About-me.
    static const ImWchar text_ranges[] = {
        0x0020, 0x00FF, 0x0400, 0x052F, 0x2000, 0x206F, 0
    };
    static const char* regular_paths[] = {
        "/system/fonts/Roboto-Regular.ttf",
        "/system/fonts/RobotoStatic-Regular.ttf",
        "/system/fonts/NotoSans-Regular.ttf",
        "/product/fonts/Roboto-Regular.ttf",
        nullptr
    };
    static const char* bold_paths[] = {
        "/system/fonts/Roboto-Bold.ttf",
        "/system/fonts/RobotoStatic-Bold.ttf",
        "/system/fonts/NotoSans-Bold.ttf",
        "/product/fonts/Roboto-Bold.ttf",
        nullptr
    };
    auto android_font = [&](const char* const* candidates, float pixels) -> ImFont* {
        for (int i = 0; candidates[i]; ++i) {
            if (::access(candidates[i], R_OK) != 0) continue;
            ImFont* loaded = io.Fonts->AddFontFromFileTTF(
                candidates[i], pixels, nullptr, text_ranges);
            if (loaded) return loaded;
        }
        // Built-in ImGui fallback if Android's system font paths differ.
        ImFontConfig cfg;
        cfg.SizePixels = pixels;
        cfg.GlyphRanges = text_ranges;
        return io.Fonts->AddFontDefault(&cfg);
    };
    fontBold = android_font(bold_paths, 32.f);
    fontMedium = android_font(regular_paths, 28.f);
    fontDesc = android_font(regular_paths, 22.f);
    io.FontDefault = fontMedium;

    // esp[] is a static array. Let ImGui copy it instead of later freeing
    // static storage during ImFontAtlas::ClearInputData()/DestroyContext().
    ImFontConfig esp_cfg;
    esp_cfg.FontDataOwnedByAtlas = false;
    espFont = io.Fonts->AddFontFromMemoryTTF(esp, sizeof(esp), 18, &esp_cfg,
                                           io.Fonts->GetGlyphRangesCyrillic());

    ImGui::GetStyle().ScaleAllSizes(3.0f);
    ::g_Initialized = true;
    return true;
}

namespace {
using RenderClock = std::chrono::steady_clock;
render_timing::Sample render_sample;
double render_ms(RenderClock::time_point a, RenderClock::time_point b) {
    return std::chrono::duration<double, std::milli>(b-a).count();
}
}
render_timing::Sample last_render_timing() { return render_sample; }

void drawBegin() {
    const auto begin = RenderClock::now();
    render_sample = {};
    // Display state is IPC-backed; it need not be fetched for every frame.
    // Keep the last valid state on transient query failure.
    using Clock = std::chrono::steady_clock;
    static auto next_display_poll = Clock::time_point::min();
    const auto now = Clock::now();
    if (now >= next_display_poll) {
        const auto observed = android::ANativeWindowCreator::GetDisplayInfo();
        if (observed.width > 0 && observed.height > 0) displayInfo = observed;
        next_display_poll = Clock::now() + std::chrono::milliseconds(100);
    }
    render_sample.display_ms = render_ms(begin, RenderClock::now());
    if (::orientation != displayInfo.orientation) {
        ::orientation = displayInfo.orientation;
        touch::update(displayInfo.width, displayInfo.height, displayInfo.orientation);
        if (g_window) {
            g_window->Pos.x = 100;
            g_window->Pos.y = 125;
        }
    }

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplAndroid_NewFrame(native_window_screen_x, native_window_screen_y);
    touch::pump();
    ImGui::NewFrame();
    render_sample.begin_ms = render_ms(begin, RenderClock::now());
}

bool drawEnd() {
    const auto submit = RenderClock::now();
    ImGui::Render();
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    const auto swap = RenderClock::now();
    render_sample.submit_ms = render_ms(submit, swap);
    const bool swapped = eglSwapBuffers(display, surface) == EGL_TRUE;
    render_sample.swap_ms = render_ms(swap, RenderClock::now());
    return swapped;
}

void shutdown() {
    // EGL may have initialized only partially; never gate its cleanup on
    // ImGui initialization having succeeded.
    if (g_Initialized) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplAndroid_Shutdown();
        ImGui::DestroyContext();
        g_Initialized = false;
    }

    if (display != EGL_NO_DISPLAY) {
        eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (context != EGL_NO_CONTEXT) {
            eglDestroyContext(display, context);
        }
        if (surface != EGL_NO_SURFACE) {
            eglDestroySurface(display, surface);
        }
        eglTerminate(display);
    }
    display = EGL_NO_DISPLAY;
    context = EGL_NO_CONTEXT;
    surface = EGL_NO_SURFACE;

    if (native_window) {
        ANativeWindow_release(native_window);
        android::ANativeWindowCreator::Destroy(native_window);
        native_window = nullptr;
    }
}
