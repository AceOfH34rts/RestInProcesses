#include "ripcord/core/conductor.hpp"

#include <cstdint>
#include <utility>

#include "ripcord/core/custody.hpp"
#include "ripcord/core/registry.hpp"

namespace ripcord {

const char* status_text(Status status) noexcept {
    switch (status) {
        case Status::Ok:
            return "ok";
        case Status::InvalidArgument:
            return "invalid argument";
        case Status::Busy:
            return "another restore is still pending";
        case Status::NoCandidate:
            return "no usable thread";
        case Status::SuspendFailed:
            return "SuspendThread failed";
        case Status::CaptureFailed:
            return "GetThreadContext failed";
        case Status::ArenaFailed:
            return "payload staging failed";
        case Status::StackFailed:
            return "stack allocation failed";
        case Status::CommitFailed:
            return "SetThreadContext failed";
        case Status::ResumeFailed:
            return "ResumeThread failed";
    }
    return "unknown";
}

Conductor::Conductor(ConductorConfig config) : config_(config) {}

Conductor::~Conductor() = default;

RedirectReport Conductor::redirect(HANDLE thread, const void* payload, std::size_t size) {
    RedirectReport report;

    if (!thread || thread == INVALID_HANDLE_VALUE || !payload || size == 0) {
        report.status = Status::InvalidArgument;
        return report;
    }
    if (config_.restore_on_return && custody::pending()) {
        report.status = Status::Busy;
        return report;
    }

    report.payload_bytes = size;

    ExecutableArena arena;
    if (!arena.stage(payload, size)) {
        report.status = Status::ArenaFailed;
        return report;
    }

    StackSlice stack;
    if (!stack.reserve(config_.stack_bytes)) {
        report.status = Status::StackFailed;
        return report;
    }

    void* resume_target = config_.restore_on_return ? reinterpret_cast<void*>(&ripcord_resume_shim)
                                                     : reinterpret_cast<void*>(&ripcord_park_shim);
    void* entry_rsp = stack.plant_return(resume_target);
    if (!entry_rsp) {
        report.status = Status::StackFailed;
        return report;
    }

    if (SuspendThread(thread) == static_cast<DWORD>(-1)) {
        report.status = Status::SuspendFailed;
        return report;
    }

    alignas(16) CONTEXT original{};
    original.ContextFlags = CONTEXT_FULL;
    if (!GetThreadContext(thread, &original)) {
        ResumeThread(thread);
        report.status = Status::CaptureFailed;
        return report;
    }

    if (config_.restore_on_return && !custody::arm(original)) {
        ResumeThread(thread);
        report.status = Status::Busy;
        return report;
    }

    alignas(16) CONTEXT redirected = original;
    redirected.ContextFlags = CONTEXT_FULL;
    redirected.Rip = reinterpret_cast<DWORD64>(arena.base());
    redirected.Rsp = reinterpret_cast<DWORD64>(entry_rsp);
    redirected.Rbp = 0;
    redirected.Rax = 0;

    if (!SetThreadContext(thread, &redirected)) {
        if (config_.restore_on_return) {
            custody::disarm();
        }
        ResumeThread(thread);
        report.status = Status::CommitFailed;
        return report;
    }

    if (ResumeThread(thread) == static_cast<DWORD>(-1)) {
        if (config_.restore_on_return) {
            custody::disarm();
        }
        // Best effort: the thread is still suspended, so put the original
        // context back before returning failure.
        SetThreadContext(thread, &original);
        report.status = Status::ResumeFailed;
        return report;
    }

    // The target may still be executing this payload and stack, so keep both
    // alive for the conductor's lifetime.
    arenas_.push_back(std::move(arena));
    stacks_.push_back(std::move(stack));

    report.status = Status::Ok;
    report.thread_id = GetThreadId(thread);
    return report;
}

RedirectReport Conductor::redirect_auto(const void* payload, std::size_t size) {
    const DWORD skip = config_.skip_calling_thread ? GetCurrentThreadId() : 0;

    for (const ThreadEntry& entry : census_local_threads(skip)) {
        if (!entry.hijackable) {
            continue;
        }

        HANDLE thread = acquire_thread(entry.id);
        if (!thread) {
            continue;
        }

        RedirectReport report = redirect(thread, payload, size);
        CloseHandle(thread);
        if (report.status == Status::Ok) {
            return report;
        }
    }

    RedirectReport report;
    report.status = Status::NoCandidate;
    return report;
}

} // namespace ripcord
