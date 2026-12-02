#include "ripcord/core/registry.hpp"

#include <tlhelp32.h>

namespace ripcord {

HANDLE acquire_thread(DWORD id) {
    const DWORD rights = THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT |
                         THREAD_QUERY_INFORMATION;
    return OpenThread(rights, FALSE, id);
}

std::vector<ThreadEntry> census_local_threads(DWORD skip_id) {
    std::vector<ThreadEntry> entries;

    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return entries;
    }

    THREADENTRY32 te{};
    te.dwSize = sizeof(te);
    const DWORD self = GetCurrentProcessId();

    if (Thread32First(snapshot, &te)) {
        do {
            if (te.th32OwnerProcessID != self) {
                continue;
            }
            if (skip_id != 0 && te.th32ThreadID == skip_id) {
                continue;
            }

            ThreadEntry entry;
            entry.id = te.th32ThreadID;
            entry.base_priority = te.tpBasePri;

            HANDLE probe = acquire_thread(entry.id);
            if (probe) {
                entry.hijackable = true;
                CloseHandle(probe);
            }

            entries.push_back(entry);
        } while (Thread32Next(snapshot, &te));
    }

    CloseHandle(snapshot);
    return entries;
}

} // namespace ripcord
