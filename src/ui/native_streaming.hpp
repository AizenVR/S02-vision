#pragma once

#include <string>

namespace vision::streaming {

// Explicitly user-triggered screen capture. The Android compositor controls
// whether individual layers are visible in the resulting media.
bool request_screenshot(const std::string& profile_directory);
bool start_recording(const std::string& profile_directory);
bool stop_recording();
void poll();
void shutdown();

bool screenshot_busy();
bool recording();
unsigned recording_seconds();
const char* screenshot_status();
const char* recording_status();
const char* saved_directory();

}  // namespace vision::streaming
