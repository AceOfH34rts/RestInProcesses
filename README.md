# Ripcord

> Thread execution redirection for Windows x64. Take a thread that is already running, point its instruction pointer somewhere else, and give it back when the work is done.

Ripcord is a small, self-contained C++17 engine for **local thread hijacking** (MITRE ATT&CK [T1055.003](https://attack.mitre.org/techniques/T1055/003/)). It does not spawn a remote thread, and it does not leave the target thread broken. A payload runs on a private stack, and when it returns the original thread is restored to the exact context it was suspended in.

```
stage payload (RW -> RX)  ->  carve private stack  ->  suspend target
      ->  capture context  ->  redirect RIP / RSP  ->  resume
      ->  payload runs  ->  payload returns  ->  restore original context
```

---

## Why this exists

Most hijack demos stop at "set `RIP`, resume, sleep forever." The thread is permanently consumed, the stack is never actually switched, and a payload that returns walks off into unmapped memory. Ripcord is built around the parts that are usually skipped:

- **The private stack is real.** `RSP` is redirected to a dedicated allocation with a 16-byte aligned top and a return slot planted for the Microsoft x64 ABI. The previous stack is never touched.
- **The thread survives.** A return shim hands the captured context back through `NtContinue`, so the hijacked thread resumes exactly where it was suspended. No `Sleep(INFINITE)`, no dead thread.
- **Payloads can return.** The built-in payloads (`forge_signal`, `forge_launch`) finish with `ret` and fall into the shim, which is what makes clean restoration possible.
- **No `THREAD_ALL_ACCESS`.** Threads are opened with only the rights a redirect needs, and the census reports which ones are actually reachable.
- **Staging never writes to executable pages.** The payload is copied into `PAGE_READWRITE`, then flipped to `PAGE_EXECUTE_READ`.
- **Failures are values, not crashes.** Every step returns a `Status`; partial work is rolled back and the target is resumed.

---

## Layout

```
Ripcord/
├── CMakeLists.txt
├── CMakePresets.json
├── build.ps1
├── cmake/
│   └── CompilerWarnings.cmake
├── assets/
│   └── banner.txt
├── include/ripcord/
│   ├── ripcord.hpp              # umbrella header + version
│   ├── core/
│   │   ├── conductor.hpp        # redirect engine, config, status
│   │   ├── custody.hpp          # captured-context custody + resume shims
│   │   └── registry.hpp         # thread census / handle acquisition
│   ├── memory/
│   │   ├── arena.hpp            # RW->RX executable staging region
│   │   └── stack_slice.hpp      # private aligned stack + return slot
│   └── payload/
│       └── forge.hpp            # payload byte builders
└── src/
    ├── ripcord.cpp
    ├── app/
    │   └── ripcord_cli.cpp      # demo driver / CLI
    ├── core/
    │   ├── conductor.cpp
    │   ├── custody.cpp
    │   └── registry.cpp
    ├── memory/
    │   ├── arena.cpp
    │   └── stack_slice.cpp
    └── payload/
        └── forge.cpp
```

---

## Build

Windows x64 toolchain required (MSVC recommended).

```powershell
# One shot
.\build.ps1

# Or with CMake presets
cmake --preset windows-x64
cmake --build --preset release
```

Output: `build/Release/ripcord.exe`.

---

## Usage

```text
ripcord [options]

  --list              print the thread census and exit
  --auto              pick a target thread automatically
  --launch <exe>      run <exe> from the hijacked thread (e.g. calc.exe)
  --help              show usage
```

Default run spawns a worker thread, lets it heartbeat, redirects it with a marker payload, then confirms two things: the marker was written by the hijacked thread **and** the worker kept ticking after control was returned to it.

```text
Ripcord 1.0.0  -  thread execution redirection
------------------------------------------------
spawned worker tid=24180
payload: write marker 0x52C0DE and return
redirect ok on tid=24180 (18 payload bytes)
marker observed: 0x52C0DE written by the hijacked thread
thread restored and still alive
worker heartbeats during observation window: 3 -> 5
done.
```

`--launch calc.exe` uses a generated `WinExec` payload instead. Because the target thread lives in the same process, `WinExec` is resolved live and embedded, the payload calls it, balances its own stack, and returns — so the thread is restored even after launching a process.

---

## How the redirect works

1. **Stage.** `ExecutableArena` allocates RW, copies the payload, then flips it to RX.
2. **Stack.** `StackSlice` carves a private stack and plants the resume shim at `top - 16`. The payload starts at that slot, so the ABI is honored and `ret` lands on the shim with `RSP % 16 == 8`.
3. **Suspend + capture.** `SuspendThread`, then `GetThreadContext` with `CONTEXT_FULL`.
4. **Custody.** The original context is stashed by `custody::arm` before anything is modified, so a rollback is always possible.
5. **Redirect.** A copy of the context gets `Rip = payload`, `Rsp = return slot`, `Rbp = 0`, `Rax = 0`, and is committed with `SetThreadContext`.
6. **Resume.** `ResumeThread` starts the payload.
7. **Return.** The payload ends with `ret`, enters `ripcord_resume_shim`, and `NtContinue` restores the captured context. Execution continues at the original `RIP` on the original stack.

### Stack frame at payload entry

```
        higher addresses
        +----------------------------+  top (16-byte aligned)
        |  return slot -> shim       |  top - 16   (RSP on entry)
        +----------------------------+
        |  payload stack (grows down)|
        |            ...             |
        +----------------------------+  stack base
        lower addresses
```

When the payload executes `ret`, `RSP` moves to `top - 8` and the shim is entered exactly as a normal `call` would leave the stack.

---

## Payloads

`forge_signal(target, value)` emits:

```asm
mov rax, target      ; 48 B8 <imm64>
mov ecx, value       ; B9 <imm32>
mov [rax], ecx       ; 89 08
ret                  ; C3
```

`forge_launch(command, winexec)` emits a returning `WinExec` caller:

```asm
sub rsp, 0x20        ; shadow space, keep alignment
mov rax, winexec     ; 48 B8 <imm64>
lea rcx, [rip+cmd]   ; 48 8D 0D <disp32>
mov edx, SW_SHOWNORMAL
call rax
add rsp, 0x20
ret
cmd: "..."           ; appended, RIP-relative
```

Both are position-independent and end in `ret` by design.

---

## Design notes

- **Single active restore.** One thread is redirected at a time while a restore is pending; a second redirect returns `Status::Busy` rather than racing the custody slot. This is deliberate — the custody buffer is a single slot.
- **Suspend counts are not stacked.** The engine assumes the target is not already suspended by someone else. A thread with a non-zero suspend count will not run the payload after a single `ResumeThread`.
- **Payload lifetime.** The conductor owns the arena and stack for its own lifetime, because the target thread may still be executing them. Keep the conductor alive until the thread has returned.
- **TEB stack limits are not rewritten.** The private stack is a normal committed allocation; the thread's `TEB->StackLimit` / `StackBase` still describe the original stack. Simple payloads and most API calls are fine with this. A payload that triggers deep stack probing against the TEB limits is the edge case to know about.
- **Fallback restore.** If `NtContinue` cannot be resolved, `RtlRestoreContext` is tried; if neither is available, the thread parks instead of running into an undefined state.

---

## Detection surface

Useful when auditing or building detections for this technique:

- `SuspendThread` / `ResumeThread` pairs against another thread in the same process, especially followed by `SetThreadContext`.
- `GetThreadContext` / `SetThreadContext` against a thread that is not the caller.
- `VirtualAlloc` with `PAGE_EXECUTE_READ` in a region with no backing image, followed by a context change to that region.
- Thread start addresses / RIP values that leave their owning module.
- ETW and kernel callbacks on thread context changes; Sysmon event 8 (CreateRemoteThread) does **not** catch local RIP redirection, which is why context-based detections matter.

---

## References

- [MITRE ATT&CK — T1055.003: Thread Execution Hijacking](https://attack.mitre.org/techniques/T1055/003/)
- [`SetThreadContext`](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-setthreadcontext)
- [`GetThreadContext`](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-getthreadcontext)
- [`NtContinue` / context restoration](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/ntifs/nf-ntifs-ntcontinue)
- [Windows Internals, Part 1 — Russinovich et al.](https://learn.microsoft.com/en-us/sysinternals/resources/windows-internals)

---

## License

MIT — see [LICENSE](LICENSE).
