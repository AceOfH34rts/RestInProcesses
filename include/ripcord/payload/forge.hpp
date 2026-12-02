#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ripcord {

// Build a payload that writes a 32-bit value to `target` and returns cleanly.
// Proves execution without spawning anything and exercises the restore path.
std::vector<std::uint8_t> forge_signal(void* target, std::uint32_t value);

// Build a payload that calls WinExec(command, SW_SHOWNORMAL) and then returns,
// so the hijacked thread continues normally afterwards. `winexec` must be the
// resolved address of WinExec in the current process; same-process threads
// share the same module mapping, so the address is valid for them too.
std::vector<std::uint8_t> forge_launch(const std::string& command, void* winexec);

} // namespace ripcord
