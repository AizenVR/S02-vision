#pragma once
#include <cstdint>
namespace native_chat {
void tick(uint64_t world, uint64_t local_player);
void pause();
void shutdown();
const char* status();
}
