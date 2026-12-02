#pragma once

// Ripcord - thread execution redirection.
// Umbrella header: pulls in the public surface.

#include "ripcord/core/conductor.hpp"
#include "ripcord/core/custody.hpp"
#include "ripcord/core/registry.hpp"
#include "ripcord/memory/arena.hpp"
#include "ripcord/memory/stack_slice.hpp"
#include "ripcord/payload/forge.hpp"

namespace ripcord {

// Human-readable version string.
const char* version() noexcept;

} // namespace ripcord
