# Android NDK application configuration
# Target only 64-bit ARM Android devices (arm64-v8a).
# This project does not produce x86_64 emulator binaries.
APP_ABI := arm64-v8a

# Minimum API level. >= 21 required for PIE executables.
APP_PLATFORM := android-23

# c++_static keeps the final binary self-contained and smaller.
APP_STL := c++_static

APP_CPPFLAGS := \
    -std=c++17 \
    -fno-rtti \
    -fexceptions \
    -fvisibility=hidden \
    -fvisibility-inlines-hidden \
    -fno-unwind-tables \
    -fno-asynchronous-unwind-tables \
    -Oz

APP_LDFLAGS := \
    -Wl,--gc-sections \
    -Wl,--strip-all \
    -Wl,--build-id=none \
    -Wl,--hash-style=gnu \
    -Wl,--no-undefined \
    -pie \
    -Wl,-z,relro \
    -Wl,-z,now \
    -Wl,-z,noexecstack
