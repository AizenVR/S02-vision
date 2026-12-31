# Android.mk

LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)

LOCAL_MODULE           := eeeww

LOCAL_SRC_FILES := \
    ../src/main.cpp \
    ../src/ui/menu.cpp \
    ../src/ui/native_streaming.cpp \
    ../src/ui/bar.cpp \
    ../src/ui/native_banner.cpp \
    ../src/ui/native_assets.cpp \
    ../src/ui/widgets/widgets.cpp \
    ../src/func/visuals.cpp \
    ../src/advanced/xuwyx/Shared/Math/Source/curves.cpp \
    ../src/advanced/xuwyx/Features/ESP/Source/core.cpp \
    ../src/advanced/xuwyx/Features/ESP/Grenades/Source/grenade_physics.cpp \
    ../src/advanced/xuwyx/Features/ESP/Grenades/Source/trajectory.cpp \
    ../src/func/combat.cpp \
    ../src/func/curtis_skins.cpp \
    ../src/func/triggerbot.cpp \
    ../src/func/curtis_silent_runtime.cpp \
    ../src/func/external_chams.cpp \
    ../src/func/curtis_chams.cpp \
    ../src/game/native_awall.cpp \
    ../src/func/exploits.cpp \
    ../src/func/native_third_person.cpp \
    ../src/func/native_recoil.cpp \
    ../src/func/native_anti_aim.cpp \
    ../src/func/native_movement.cpp \
    ../src/func/native_peeker.cpp \
    ../src/protect/oxorany.cpp \
    ../src/ui/preview/model.cpp \
    ../src/ui/preview/assets.cpp \
    ../src/ui/preview/stage.cpp \
    ../includes/draw/Android_draw/draw.cpp \
    ../includes/draw/Android_touch/Touch.cpp \
    ../includes/draw/ImGui/imgui.cpp \
    ../includes/draw/ImGui/imgui_draw.cpp \
    ../includes/draw/ImGui/imgui_tables.cpp \
    ../includes/draw/ImGui/imgui_widgets.cpp \
    ../includes/draw/ImGui/backends/imgui_impl_android.cpp \
    ../includes/draw/ImGui/backends/imgui_impl_opengl3.cpp

LOCAL_C_INCLUDES := \
    $(LOCAL_PATH)/../includes \
    $(LOCAL_PATH)/../includes/fonts \
    $(LOCAL_PATH)/../includes/internal/stb \
    $(LOCAL_PATH)/../includes/internal \
    $(LOCAL_PATH)/../includes/internal/ImGui \
    $(LOCAL_PATH)/../includes/internal/ImGui/backends \
    $(LOCAL_PATH)/../includes/draw/ImGui \
    $(LOCAL_PATH)/../includes/draw/ImGui/backends \
    $(LOCAL_PATH)/../src \
    $(LOCAL_PATH)/../src/ui

LOCAL_CPPFLAGS := \
    -std=c++17 \
    -fno-rtti \
    -fexceptions \
    -fvisibility=hidden \
    -fvisibility-inlines-hidden \
    -Oz \
    -ffunction-sections \
    -fdata-sections \
    -fomit-frame-pointer \
    -Wno-error=format-security \
    -fno-color-diagnostics \
    -fmerge-all-constants \
    -fno-ident

LOCAL_LDFLAGS := \
    -Wl,--gc-sections \
    -Wl,--strip-all \
    -Wl,--build-id=none \
    -Wl,--no-undefined \
    -pie \
    -Wl,-z,relro \
    -Wl,-z,now \
    -Wl,-z,noexecstack

LOCAL_LDLIBS := \
    -llog \
    -landroid \
    -lEGL \
    -lGLESv3 \
    -ldl \
    -lm \
    -lz

include $(BUILD_EXECUTABLE)
