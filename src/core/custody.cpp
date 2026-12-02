#include "ripcord/core/custody.hpp"

#include <atomic>
#include <cstring>
#include <mutex>
#include <windows.h>

namespace {

std::atomic<bool> g_armed{false};
alignas(16) CONTEXT g_saved{};
std::mutex g_custody_lock;

using nt_continue_fn = LONG(NTAPI*)(PCONTEXT, BOOLEAN);
using rtl_restore_fn = void(NTAPI*)(PCONTEXT, PVOID);

// GetProcAddress returns a generic FARPROC; funnel it through storage with a
// defined size instead of a direct function-pointer cast.
template <typename Fn>
Fn resolve_export(HMODULE module, const char* name) {
    FARPROC symbol = module ? GetProcAddress(module, name) : nullptr;
    Fn resolved = nullptr;
    static_assert(sizeof(resolved) == sizeof(symbol), "function pointer size mismatch");
    std::memcpy(&resolved, &symbol, sizeof(resolved));
    return resolved;
}

nt_continue_fn resolve_nt_continue() {
    static const nt_continue_fn fn =
        resolve_export<nt_continue_fn>(GetModuleHandleW(L"ntdll.dll"), "NtContinue");
    return fn;
}

rtl_restore_fn resolve_rtl_restore() {
    static const rtl_restore_fn fn =
        resolve_export<rtl_restore_fn>(GetModuleHandleW(L"ntdll.dll"), "RtlRestoreContext");
    return fn;
}

[[noreturn]] void park_forever() {
    for (;;) {
        ::Sleep(INFINITE);
    }
}

} // namespace

extern "C" void ripcord_resume_shim(void) {
    if (!g_armed.load(std::memory_order_acquire)) {
        park_forever();
    }

    alignas(16) CONTEXT ctx = g_saved;
    g_armed.store(false, std::memory_order_release);

    // NtContinue switches the current thread to the captured context and
    // resumes at its original RIP, which is the cleanest way to give the
    // thread back to whatever it was doing before the redirect.
    if (nt_continue_fn nt_continue = resolve_nt_continue()) {
        nt_continue(&ctx, FALSE);
    }
    if (rtl_restore_fn rtl_restore = resolve_rtl_restore()) {
        rtl_restore(&ctx, nullptr);
    }

    // If neither restore path is available the thread parks rather than
    // running into an undefined state.
    park_forever();
}

extern "C" void ripcord_park_shim(void) {
    park_forever();
}

namespace ripcord::custody {

bool arm(const CONTEXT& original) {
    std::lock_guard<std::mutex> guard(g_custody_lock);
    if (g_armed.load(std::memory_order_relaxed)) {
        return false;
    }
    g_saved = original;
    g_armed.store(true, std::memory_order_release);
    return true;
}

void disarm() {
    std::lock_guard<std::mutex> guard(g_custody_lock);
    g_armed.store(false, std::memory_order_release);
}

bool pending() noexcept {
    return g_armed.load(std::memory_order_acquire);
}

} // namespace ripcord::custody
