#pragma once

#include <windows.h>

#include <vector>

namespace ripcord {

struct ThreadEntry {
    DWORD id = 0;
    LONG base_priority = 0;
    bool hijackable = false;
};

// Snapshot the threads of the current process, optionally skipping one id
// (usually the caller). An entry is marked `hijackable` when the minimal
// rights a redirect needs can actually be obtained.
std::vector<ThreadEntry> census_local_threads(DWORD skip_id = 0);

// Open a thread with only the rights a redirect needs, never THREAD_ALL_ACCESS.
HANDLE acquire_thread(DWORD id);

} // namespace ripcord
