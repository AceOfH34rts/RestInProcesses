#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "ripcord/ripcord.hpp"

namespace {

volatile LONG g_signal = 0;
volatile LONG g_ticks = 0;
volatile LONG g_stop = 0;

DWORD WINAPI worker_main(void*) {
    for (;;) {
        if (g_stop != 0) {
            break;
        }
        const LONG tick = InterlockedIncrement(&g_ticks);
        std::printf("  [worker] heartbeat %ld  (tid=%lu)\n", tick,
                    static_cast<unsigned long>(GetCurrentThreadId()));
        Sleep(350);
    }
    return 0;
}

void print_banner() {
    std::printf("Ripcord %s  -  thread execution redirection\n", ripcord::version());
    std::printf("------------------------------------------------\n");
}

void print_usage(const char* argv0) {
    std::printf(
        "usage: %s [options]\n"
        "  --list              print the thread census and exit\n"
        "  --auto              pick a target thread automatically\n"
        "  --launch <exe>      run <exe> from the hijacked thread (e.g. calc.exe)\n"
        "  --help              show this text\n",
        argv0);
}

} // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    print_banner();

    bool list_only = false;
    bool auto_target = false;
    std::string launch_target;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--list") {
            list_only = true;
        } else if (arg == "--auto") {
            auto_target = true;
        } else if (arg == "--help" || arg == "-h") {
            print_usage(argv[0]);
            return 0;
        } else if (arg == "--launch") {
            if (i + 1 >= argc) {
                std::printf("--launch needs a value\n");
                return 2;
            }
            launch_target = argv[++i];
        } else {
            std::printf("unknown option: %s\n", arg.c_str());
            print_usage(argv[0]);
            return 2;
        }
    }

    if (list_only) {
        std::printf("thread census (pid=%lu):\n",
                    static_cast<unsigned long>(GetCurrentProcessId()));
        for (const auto& entry : ripcord::census_local_threads(0)) {
            std::printf("  tid=%-6lu priority=%-3ld hijackable=%s\n",
                        static_cast<unsigned long>(entry.id),
                        static_cast<long>(entry.base_priority),
                        entry.hijackable ? "yes" : "no");
        }
        return 0;
    }

    HANDLE worker = nullptr;
    if (!auto_target) {
        worker = CreateThread(nullptr, 0, worker_main, nullptr, 0, nullptr);
        if (!worker) {
            std::printf("CreateThread failed: %lu\n", GetLastError());
            return 1;
        }
        std::printf("spawned worker tid=%lu\n",
                    static_cast<unsigned long>(GetThreadId(worker)));
        Sleep(300);
    }

    ripcord::ConductorConfig config;
    config.restore_on_return = true;
    ripcord::Conductor conductor(config);

    std::vector<std::uint8_t> payload;
    if (!launch_target.empty()) {
        void* winexec = reinterpret_cast<void*>(
            GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "WinExec"));
        if (!winexec) {
            std::printf("could not resolve WinExec\n");
            return 1;
        }
        payload = ripcord::forge_launch(launch_target, winexec);
        std::printf("payload: launch '%s' and return\n", launch_target.c_str());
    } else {
        payload = ripcord::forge_signal(const_cast<LONG*>(&g_signal), 0x52C0DEu);
        std::printf("payload: write marker 0x52C0DE and return\n");
    }

    ripcord::RedirectReport report =
        auto_target ? conductor.redirect_auto(payload.data(), payload.size())
                    : conductor.redirect(worker, payload.data(), payload.size());

    if (report.status != ripcord::Status::Ok) {
        std::printf("redirect failed: %s\n", ripcord::status_text(report.status));
        if (worker) {
            g_stop = 1;
            WaitForSingleObject(worker, 2000);
            CloseHandle(worker);
        }
        return 1;
    }

    std::printf("redirect ok on tid=%lu (%zu payload bytes)\n",
                static_cast<unsigned long>(report.thread_id), report.payload_bytes);

    bool restored = false;
    for (int i = 0; i < 40; ++i) {  // up to ~4s
        if (ripcord::custody::pending()) {
            Sleep(100);
            continue;
        }
        restored = true;
        break;
    }

    if (!restored) {
        std::printf("warning: restore did not complete in time\n");
    } else if (!launch_target.empty()) {
        std::printf("thread restored; '%s' should now be visible\n", launch_target.c_str());
    } else {
        for (int i = 0; i < 20 && g_signal == 0; ++i) {
            Sleep(100);
        }
        if (g_signal != 0) {
            std::printf("marker observed: 0x%lX written by the hijacked thread\n",
                        static_cast<unsigned long>(g_signal));
        } else {
            std::printf("warning: marker not observed\n");
        }
        std::printf("thread restored and still alive\n");
    }

    if (worker) {
        const LONG before = g_ticks;
        Sleep(800);
        const LONG after = g_ticks;
        std::printf("worker heartbeats during observation window: %ld -> %ld\n",
                    static_cast<long>(before), static_cast<long>(after));
        g_stop = 1;
        WaitForSingleObject(worker, 2000);
        CloseHandle(worker);
    }

    std::printf("done.\n");
    return 0;
}
