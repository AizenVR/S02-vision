// Adapted from "3 лицо(1).zip" / native_third_person.hpp.
// Original source credit: @imguisource_bot / @ImGui_Source_FIXNEY / @il2cpp_src.
#pragma once
#include <cstdint>
namespace native_third_person {
void tick(bool enabled, float distance, float height, float shoulder, uint64_t local);
void pause();
bool active();
uint64_t camera();
const char* status();
}
