#pragma once
// Read-only verification of hook sites in the actual running game process.
// This intentionally does not install a hook or report feature activation.
namespace native_anti_aim_probe {
void tick(bool requested) noexcept;
const char* status() noexcept;
}
