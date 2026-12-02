# r!pCORD

> Windows x64 thread hijacking. Redirect a running thread, execute, restore.

**MITRE:** T1055.003

```text
RW → RX → private stack → suspend
→ capture context → hijack RIP/RSP
→ resume → payload → restore
```

---

## Layout

```text
Ripcord/
├── CMakeLists.txt
├── CMakePresets.json
├── build.ps1
├── cmake/
├── assets/
├── include/ripcord/
│   ├── ripcord.hpp
│   ├── core/
│   │   ├── conductor.hpp
│   │   ├── custody.hpp
│   │   └── registry.hpp
│   ├── memory/
│   │   ├── arena.hpp
│   │   └── stack_slice.hpp
│   └── payload/
│       └── forge.hpp
└── src/
    ├── ripcord.cpp
    ├── app/
    ├── core/
    ├── memory/
    └── payload/
```

---

## Build

Windows x64 · MSVC · CMake

## Usage

```text
ripcord [options]

  --list          List threads
  --auto          Auto-select target
  --launch <exe>  Launch process
  --help          Show help
```

Default demo: hijack → marker → restore → heartbeat check.

```text
Ripcord 1.0.0
-------------------------------
target: worker (24180)
payload: 0x52C0DE
[+] suspended
[+] context captured
[+] RIP redirected
[+] payload executed
[+] context restored
[+] worker alive | ticks: 3 → 5
done.
```

---

## Execution Flow

1. **Stage** — RW allocation → RX.
2. **Stack** — Private stack + return shim.
3. **Capture** — Suspend + `GetThreadContext`.
4. **Custody** — Save original context.
5. **Redirect** — Set RIP/RSP.
6. **Execute** — Resume target.
7. **Restore** — Shim → `NtContinue`.

### Stack

```text
       HIGH
  +------------------+
  | Return → shim    |
  +------------------+
  | Payload stack ↓  |
  +------------------+
        LOW
```

---

## Payloads

**Signal**
```asm
mov rax, target
mov ecx, value
mov [rax], ecx
ret
```

**Launch**
```asm
sub rsp, 0x20
mov rax, winexec
lea rcx, [rip+cmd]
mov edx, 1
call rax
add rsp, 0x20
ret
```

---

## Design Notes

- Single active redirect (`Busy` on conflict).
- Assumes target isn't already suspended.
- Conductor owns payload + stack lifetime.
- Original TEB stack limits unchanged.
- Restore fallback: `NtContinue` → `RtlRestoreContext`.
- Failed restore: park thread.

---

## Detection Surface

- `SuspendThread` / `GetThreadContext` / `SetThreadContext`.
- Private executable memory (RW → RX).
- RIP outside owning module.
- Context changes followed by resume.
- Sysmon Event 8 does not detect local RIP redirection.

---

## References

- [MITRE T1055.003](https://attack.mitre.org/techniques/T1055/003/)
- [SetThreadContext](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-setthreadcontext)
- [GetThreadContext](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-getthreadcontext)
- [Windows Internals](https://learn.microsoft.com/en-us/sysinternals/resources/windows-internals)

---

## License

MIT — see [LICENSE].
