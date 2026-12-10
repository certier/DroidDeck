# Review: origin/armv8.0-support @ 7e6c1799c1cdb05ac3e9c4afcf4e35d0b1aeaa3b

Reviewer: Agent B. Date: 2026-12-10. Verdict: **do not merge to phone-main yet.**

CI fact: workflow run 48313940955 (`lse-emu.yml`, pull_request, head
`7e6c179`) completed with conclusion success. Workflow run 48311727215
(`build-bionic-runtime.yml`, push, head `1c98bab`, parent of the doc
commits) completed with conclusion success and uploaded artifact
`droiddeck-bionic-runtime-1c98bab407a129616a64b14b5f324c929e1587f3`
(artifact id 16290176411, not expired). That zip contains
`DroidDeck-Bionic-14.1-r25-aarch64.tar.xz`. Later doc-only commits did
not rebuild the tool.

## What the branch actually changes

`git diff --stat origin/main...7e6c179` is 12 files. The bionic launcher
(`tools/bionic-runtime/tool/launch.sh`) prepends
`files/runtime/preload/liblse_emu.so` when any `/proc/cpuinfo` `Features:`
line lacks the exact token `atomics`, and defaults `LSE_EMU=1`,
`LSE_EMU_PATCH=1`, `LSE_EMU_STATS=1`, `LSE_EMU_LOG` under the session log
dir. `tools/bionic-runtime/build.sh` compiles that library with the NDK
`-march=armv8-a -mno-outline-atomics` and rejects LSE mnemonics in the
library via `objdump -d`. QEMU coverage is in `tools/tests/test_lse_emu.py`
and `.github/workflows/lse-emu.yml`. I did not re-run QEMU here.

`execshim.c` `execve` forwards the caller's `envp` unchanged (the
`real(file, args, envp)` call). A wine process started by `wine_()` with
`LD_PRELOAD` set on that command therefore passes that preload to a child
whose `execve` goes through execshim. Whether Wine builds a fresh
environment without `LD_PRELOAD` for `winedevice.exe` is **UNVERIFIED**
(Wine sources are not in this tree; the layer is a downloaded WCP).

`launch.sh` starts `gstag` through `linker64` without `LD_PRELOAD`.
Encoding scan of the r25 `gstag` text found no LSE candidate words, so
this is inconsistent but not a demonstrated SIGILL.

## Whole-tool scan (r25 archive)

Method: `tools/armv8-rebuild/scan_lse_text.py` logic (executable sections
only). No `llvm-objdump` or `aarch64-linux-gnu-objdump` is installed in
this sandbox, and `apt-get` cannot install packages here, so Agent A's
mnemonic counts were **not** reproduced with objdump. Encoding hits inside
`.text` can still be literal pools. Where a word sits between ordinary
A64 instructions and a branch, it is real code.

Archive identity: version file text is `1796822717 DroidDeck-Bionic-14.1-r25`.
`files/runtime/preload/liblse_emu.so` is present.

Counts (encoding candidates in executable sections):

| File | ELF/PE machine | Candidates | Note |
|---|---|---|---|
| `files/lib/wine/aarch64-unix/winebus.so` | ELF 183 | 3 amo | Matches Agent A's objdump count of 3. Words include `0xb8e00020`, `0xb8e01020`. |
| `files/lib/wine/aarch64-unix/ntdll.so` | ELF 183 | 4 amo + 6 cas | Agent A reported 6 objdump mnemonics. Pair `0xc87f0500`, `0xc8290500` at file offset `0x1a72b4` is in straight-line code (movs, then this pair, then `cbnz`). Not all 10 are mnemonic-confirmed. |
| `files/bin/wineserver` | ELF 183 | 2 amo + 6 cas | Same pair pattern at `0x187d68`. Not in Agent A's targeted sample. |
| `files/lib/wine/aarch64-unix/lsteamclient.so` | ELF 183 | 80 amo + 132 cas | Upper bound; not mnemonic-confirmed. |
| `files/lib/wine/aarch64-unix/libwow64fex.so` | ELF 183 | 0 | Agrees with Agent A's "zero" for the unix stub. |
| `files/lib/wine/aarch64-unix/libarm64ecfex.so` | ELF 183 | 0 | Same. |
| `files/lib/wine/aarch64-windows/libwow64fex.dll` | PE `0xAA64` | 150 amo + 197 cas | Agent A reported 305 objdump hits. Same order of magnitude. ARM64EC can alias. A copy exists under `files/runtime/fex/`. |
| `files/lib/wine/aarch64-windows/libarm64ecfex.dll` | PE **`0x8664`** | not scanned | This is an AMD64 PE, not AArch64. Agent A's "305 LSE mnemonic hits" in this file is **not accepted**. `llvm-objdump -d` on an x86-64 image does not disassemble AArch64 LSE unless forced, and forcing it counts x86 bytes. |
| `liblse_emu.so` | ELF 183 | 3 cas-class words | CI objdump gate in `build.sh` passed for this artifact (`grep` would have failed the job). Those words were not printed as LSE mnemonics. Not treated as LSE in the library. |
| name `wineusb.sys` | absent | | No path in the archive matches `wineusb`. `usbd.sys` exists (aarch64-windows and `default_pfx/.../drivers/usbd.sys`). One encoding candidate in the prefix copy only. The phone's `wineusb.sys+0x113fc` (`swpal x8, x8, [x9]`) is from tool r104, a different build. Module identity remains **UNVERIFIED**. |

ELF AArch64 files seen: 381. ELF files with at least one candidate: 112.
That set includes bionic-side libraries (`libglib`, `libzmq`, Turnip
`libvulkan_freedreno_wayland_a8xx_*.so`, `libfakeinput.so`), not only Wine.
PE `0xAA64` files seen: 855, of which 167 had at least one candidate.
Those PE numbers are an upper bound because executable sections contain
data and, for ARM64EC, foreign instruction bytes.

`check_armv8_a.py` raises if objdump does not label a module AArch64, so
it cannot scan this mixed tree in one invocation. That matches why the
previous audit was a sample.

## Signal handling (code read, not device-tested)

`tools/linuxfs/lse-emu/lse_emu.c` (same sources the bionic .so is built from):

- Installs `SIGILL` with `SA_SIGINFO|SA_ONSTACK|SA_NODEFER` from an IFUNC
  (`early_install` via `rt_sigaction`) and again from the constructor.
- Interposes `sigaction`, `signal`, `sigprocmask`, `pthread_sigmask`,
  `syscall` for `SYS_rt_sigaction`/`SYS_rt_sigprocmask`, and `prctl` /
  `syscall` for `PR_SET_SECCOMP` (disables patching if a filter is installed).
- Forwards a previous `SIGILL` handler after it decides the fault is not
  an emulated LSE site (`forward_app_sigill`).
- `pthread_atfork` child hook `reset_after_fork` keeps the forking thread's
  handler. An `exec` only reinstalls it if the new image loads the preload.
- Log line on startup, only when `LSE_EMU=1` and `LSE_EMU_LOG` is set:
  `pid=<n> start patch=<0|1> exe=<readlink /proc/self/exe>`.
  Destructor logs `exit` stats. `logwrite` uses `O_APPEND`. There is no
  `comm=` field. On bionic, `exe` is often `linker64` because of the
  execshim handoff (`execshim.c` comment: `/proc/self/exe` is linker64).
  Per-process proof via `exe=` alone will **not** distinguish
  `wineserver` from `winedevice.exe` until something logs
  `/proc/self/cmdline`. That is a gap in the current log format. Agent A
  owns the launcher; the library is shared. Requested below.
- A direct `svc` that does not pass the interposed `syscall`/`sigaction`
  symbols is invisible to the hooks. Whether this Wine and this FEX use
  raw `svc` for `rt_sigaction` is **UNVERIFIED**.
- Patching is limited to file-backed ranges recorded from
  `/proc/self/maps` (see the comment above the maps parser). Wine PE
  mappings that are anonymous are not patched; they stay on the trap
  path if the trap handler is installed. Android 16 `mprotect` / seccomp
  behavior is **UNVERIFIED**. `LSE_EMU_PATCH=1` is the bionic default.
  A seccomp filter that kills on `mprotect` instead of returning an error
  is not handled; the code only falls back when `mprotect` returns an error.

## Merge block

1. Correct the `libarm64ecfex.dll` audit sentence in
   `docs/arm-v8.0-steam-client.md` (Agent A owns docs). The file is PE
   `0x8664`.
2. State in that doc that r25 still contains LSE in `ntdll.so`,
   `winebus.so`, and `wineserver`, so the preload is load-bearing and a
   missed `LD_PRELOAD` is still a SIGILL. The current doc samples ntdll
   and winebus but not wineserver.
3. Device test is still pending. This review does not claim the phone
   will boot Wine. It also does not claim the preload is wrong.

I will approve a follow-up that fixes (1) and (2) and does not weaken the
QEMU tests or the "atomics" gate. I am not approving `7e6c179` as
`phone-main` head.
