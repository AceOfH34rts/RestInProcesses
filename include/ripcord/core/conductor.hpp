#pragma once

#include <windows.h>

#include <cstddef>
#include <vector>

#include "ripcord/memory/arena.hpp"
#include "ripcord/memory/stack_slice.hpp"

namespace ripcord {

enum class Status {
    Ok = 0,
    InvalidArgument,
    Busy,
    NoCandidate,
    SuspendFailed,
    CaptureFailed,
    ArenaFailed,
    StackFailed,
    CommitFailed,
    ResumeFailed,
};

const char* status_text(Status status) noexcept;

struct ConductorConfig {
    bool restore_on_return = true;
    bool skip_calling_thread = true;
    std::size_t stack_bytes = 0x10000;
};

struct RedirectReport {
    Status status = Status::InvalidArgument;
    DWORD thread_id = 0;
    std::size_t payload_bytes = 0;
};

// Orchestrates a single-thread redirect:
//   stage payload -> private stack -> suspend -> capture -> redirect RIP -> resume
// The payload and stack stay owned by the conductor so the target thread may
// keep executing them for the conductor's lifetime.
class Conductor {
public:
    explicit Conductor(ConductorConfig config = {});
    ~Conductor();

    Conductor(const Conductor&) = delete;
    Conductor& operator=(const Conductor&) = delete;

    RedirectReport redirect(HANDLE thread, const void* payload, std::size_t size);

    // Enumerate local threads (skipping the caller by default) and redirect the
    // first thread that can be opened with the required rights.
    RedirectReport redirect_auto(const void* payload, std::size_t size);

private:
    ConductorConfig config_;
    std::vector<ExecutableArena> arenas_;
    std::vector<StackSlice> stacks_;
};

} // namespace ripcord
