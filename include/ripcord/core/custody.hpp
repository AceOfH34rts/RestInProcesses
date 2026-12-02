#pragma once

#include <windows.h>

// Context custody: holds a captured thread context between the moment a thread
// is redirected and the moment its payload returns. The resume shim restores
// the thread and lets it continue where it was suspended.
extern "C" {
void ripcord_resume_shim(void);
void ripcord_park_shim(void);
}

namespace ripcord::custody {

// Stash the original context and arm the resume path.
bool arm(const CONTEXT& original);

// Forget any armed context (used when a redirect is rolled back).
void disarm();

// True while an armed context has not yet been consumed by the shim.
bool pending() noexcept;

} // namespace ripcord::custody
