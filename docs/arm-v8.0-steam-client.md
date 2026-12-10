# Steam client on ARMv8.0 CPUs

## The crash

Valve's native arm64 Steam client stopped starting on ARMv8.0 CPUs after the April 15 2026
build (client version 1776387948). The process dies with SIGILL right away, the session log
shows `"$steam_root/steamrtarm64/steam" ... Illegal instruction` and `steam exited rc=132`,
and the screen stays black.

The faulting instruction is an ARMv8.1 LSE atomic. The GDB trace in
[ValveSoftware/steam-for-linux#13288](https://github.com/ValveSoftware/steam-for-linux/issues/13288)
stops on `ldaddal x1, x0, [x0]`, with `swpa` and `casal` next to it. Earlier builds were most
likely compiled with `-moutline-atomics`, which picks LL/SC or LSE at run time. Newer builds
inline LSE. Valve has not replied on that issue, so the cause comes from the reporter's
disassembly, not from Valve.

Affected cores are the ARMv8.0 ones without LSE: Cortex-A35, A53, A57, A72 and A73. A55, A75
and later have it. On Android that covers the Snapdragon 4xx/6xx parts built on A53/A73 (for example the
Snapdragon 685 with Adreno 610 in
[Droid-Deck/DroidDeck#380](https://github.com/Droid-Deck/DroidDeck/issues/380)), plus the
Nintendo Switch, Raspberry Pi 4 and older, and the Jetson Nano outside Android.
`/proc/cpuinfo` shows it: the `Features` line has no `atomics`.

LSE is an ARMv8.1 feature. LSE-Emu users report the current client running on a Cortex-A57,
so nothing later than LSE seems to be required yet.

## What other projects do

- [SildurFX/Switchdeck](https://github.com/SildurFX/Switchdeck) (Switch, L4T Linux) lets the
  client update once, then overlays `linuxarm64`, `steamrtarm64`, `steamui` and a `steam.cfg`
  from the April build. It works there because the install script controls the whole system.
  For us a pinned client is replaced by the self updater on its next start, which is why #380
  was closed.
- [SildurFX/LSE-Emu](https://github.com/SildurFX/LSE-Emu) is a preload library by the same
  author, written to run the current arm64 client on the Switch. A SIGILL handler performs
  each LSE instruction with an LL/SC loop. With `LSE_EMU_PATCH=1` the first trap at a site
  writes an LL/SC stub within branch range and replaces the instruction with a `b` to it, so
  the site runs natively after that. It covers the full LSE set plus `LDAPR`. The author
  reports Steam, FEX, Proton games and ARMSX2 running on a Cortex-A57, with ARMSX2 close to
  native ARMv8.0 speed once patched. GPL-3.0, same as this repo.
- [Azkali/proton-arm64-a57](https://github.com/Azkali/proton-arm64-a57) rebuilds Proton 11
  arm64 (Wine, DXVK, vkd3d-proton, FEX's WoW64 and ARM64EC DLLs) with
  `-march=armv8-a -mtune=cortex-a57`. Stock Proton 11 arm64 also SIGILLs on ARMv8.0
  (`wineboot` rc=132), so the client is not the only problem for games.
- Some installers fall back to Valve's x86-64 client under FEX on CPUs without LSE. We already
  have that path (`DD_STEAM_CLIENT_ARCH=x86_64`, `droiddeck-steam-x64`), but it is slower and
  FEX itself has to be built without LSE.
- [FrankNat996/armor](https://github.com/FrankNat996/armor) notes a separate problem: the arm64
  client's ELF segments are 4K aligned, so it SIGSEGVs at once on 16K page kernels.

## This change

The session vendors LSE-Emu (`tools/linuxfs/lse-emu`, upstream commit `8bc9548`). CI and
`tools/build_local.sh` build it as `usr/local/lib/droiddeck-lse/liblse_emu.so` with
`-march=armv8-a -mno-outline-atomics`. The build fails if the library contains LSE
instructions itself.

When `/proc/cpuinfo` reports any core without `atomics`, `SessionFiles` puts the library first
in the rootfs `/etc/ld.so.preload`. `BwrapSpawner` already turns that file into `LD_PRELOAD`
for sandboxed processes. On CPUs with LSE nothing changes: the file is staged but not
preloaded, and the library would also stay idle on its own because it checks `HWCAP_ATOMICS`.

`droiddeck-session` sees the library in `ld.so.preload` and exports `LSE_EMU=1`. Runtime
instruction rewriting is disabled by default (`LSE_EMU_PATCH=0`): the emulator uses the slower
SIGILL path rather than rewriting executable code while other threads may be running it. To
opt in to patching for testing, set `LSE_EMU_PATCH=1` explicitly. With a session debug folder,
the script also sets `LSE_EMU_LOG=$DD_DEBUG_DIR/lse_emu.log`, and `session.log` gets a line
starting with `== cpu: no LSE atomics`.

The test APK targets SDK 34. To verify the expected `mprotect` restriction, run a controlled
test executable containing a known-patchable, file-backed LSE instruction with
`LSE_EMU_PATCH=1` under this APK configuration, and confirm `mprotect-failed` for that site.
A normal Steam run alone cannot establish the restriction.

## Bionic Proton runtime path (development branch)

The glibc-rootfs preload above does not automatically reach the Bionic Proton tool. The Bionic
tool starts its ARM64 Wine loader and wineserver with Android's
`/system/bin/linker64` and a separate runtime `LD_PRELOAD` list
(`tools/bionic-runtime/tool/launch.sh`). The earlier list contained
`libexecshim.so`, `libnotag.so`, `libfakeinput.so` and `libsteamshm.so`, but
not LSE-Emu. A preload staged into the glibc rootfs is therefore not evidence that Bionic
Wine loaded it.

The `armv8.0-support` branch adds a separate Bionic build and launch path:

- `tools/bionic-runtime/build.sh` builds
  `files/runtime/preload/liblse_emu.so` using the Android NDK API 30 compiler,
  `-march=armv8-a -mno-outline-atomics`, and an AArch64 objdump check before packaging.
  The same runtime pack is included in a new versioned `DroidDeck-Bionic-*-Proton`
  compatibility-tool archive; existing versions are not overwritten.
- `tools/bionic-runtime/tool/launch.sh` reads every `Features:` line in
  `/proc/cpuinfo`. If at least one reported core lacks the exact `atomics` feature and
  the new library exists, it prepends the Bionic library to that launch's preload list and
  defaults `LSE_EMU=1`, `LSE_EMU_PATCH=1`, `LSE_EMU_STATS=1`. CPUs reporting
  `atomics` are not given this preload or these defaults.
- The same launcher writes `LSE_EMU_LOG` to the session's `lse_emu.log` where the
  session log directory is available. The existing per-game/shared environment configuration
  is read by `tools/bionic-runtime/tool/proton` from
  `~/.config/droiddeck/game-environment.json`; configured variable names are placed in
  `DROIDDECK_BIONIC_KEEP` so the Bionic launcher retains user overrides. Set
  `LSE_EMU_PATCH=0` there to force trap-only mode for diagnosis/rollback.
- The library itself disables emulation on a CPU with `HWCAP_ATOMICS`; the shell-side gate
  is an additional boundary. The glibc path retains its existing patch-off default. This
  Bionic path's patch default is deliberately separate.

Patch mode is not proof that executable pages are writable on Android 16. LSE-Emu only
patches its supported file-backed instruction forms; unsupported atomics, including the
reported `SWPAL`, still use the SIGILL emulation path. An ordinary `mprotect` denial is
logged as `mprotect-failed` and the instruction remains on the trap path. A seccomp policy
that kills the process rather than returning an error cannot be recovered by that fallback.
An executable-arena allocation refusal likewise leaves the instruction on the trap path.
These behaviors are covered by QEMU tests for Cortex-A53 and Cortex-A57. A separate test-only
compile-time seam makes `patch_word()` return an error so the fallback path can be exercised;
it does not install a seccomp filter or emulate Android's SELinux policy, KGSL, Wine's complete
signal behavior, or Android 16's actual memory policy.

### Binary audit of the generated Bionic tool

The CI-built artifact `DroidDeck-Bionic-14.1-r25-aarch64.tar.xz` (build workflow
commit `1c98bab407a129616a64b14b5f324c929e1587f3`) was unpacked and disassembled with
`llvm-objdump -d`. The targeted sample produced these findings:

- `files/lib/wine/aarch64-unix/ntdll.so`: 6 LSE atomic instructions, including
  `CASAL`, `SWPAL`, `LDADDAL`, and `LDSET`. The `SWPAL x0, x0, [x1]` is at
  disassembly offset `0x1b647c`.
- `files/lib/wine/aarch64-unix/winebus.so`: 3 LSE instructions
  (`LDADDAL`, `LDCLRAL`, `LDSETAL`).
- `files/runtime/fex/aarch64-windows/libwow64fex.dll`: 305 LSE mnemonic hits.
- `files/runtime/fex/aarch64-windows/libarm64ecfex.dll`: 305 LSE mnemonic hits.
- In the same targeted scan, `wine-preloader`, `winevulkan.so`, and the two small
  FEX UnixLib stubs had zero hits.

This **confirms H1 for at least the Wine ntdll/winebus native libraries and FEX ARM64EC
Windows DLLs in this generated WCP**. It also means a runtime emulator must be present in
native Wine processes, not only the x86-64 game process. This was a targeted audit, not
a scan of every one of the 835 AArch64 files in the archive; the new
`check_armv8_a.py` remains the required gate for a future source-built baseline WCP.

The archive did not contain a file named `wineusb.sys` at the inspected WCP paths.
Therefore the device-log `wineusb.sys+0x113fc` site cannot be matched to this archive's
module by file hash or instruction offset. The device may have generated or loaded a
different Wine module/build; the attached original log/zip was not available for this
turn's binary comparison. The user-provided `SWPAL x8, x8, [x9]` observation remains
accepted as runtime evidence, but this particular module identity is **UNVERIFIED**.

**Not yet verified on device:** that the Bionic preload is loaded in every relevant Wine
process (`wineserver`, `services.exe`, `winedevice.exe`, the game host), that Wine's signal
setup and any FEX signal handling coexist with the emulator, and that Android's actual
seccomp/SELinux policy returns a recoverable error rather than killing the process. The
test's `lse_emu.log` must show separate `start` records with `exe=` values for the
processes that execute native ARM64 code. A record only for `libddexec.so` is not sufficient.

### Independent per-process mapping record (A work branch)

The Bionic `libexecshim.so` now appends an independent record to the same
`LSE_EMU_LOG` path for each process that loads the exec shim:

```text
execshim pid=<pid> ppid=<ppid> lse_mapped=1 LSE_EMU=1 comm=<name> exe=<path>
```

`lse_mapped=1` means `/proc/self/maps` contained `liblse_emu.so` when that
process initialized `libexecshim.so`. It proves the shared object was mapped in
that process, not that a particular LSE instruction executed successfully. Correlate
it by PID with the LSE library's own `start` / `exit` / `traps=` records. A
`lse_mapped=0` record means the exec shim started but the LSE emulator was not
mapped in that process.

This is source-level instrumentation only. It has not been exercised on the SM6115
phone, and the build/CI result and Agent-B review are still pending. Static binaries
or processes that do not load `libexecshim.so` cannot produce this record; their
coverage remains a separate question.

## Steam UI and graphics findings (read-only; no defaults changed)

### Steam UI / CEF

`droiddeck-session` defaults to the native `steamrtarm64/steam` client
(`steam_x64=0`, lines 863-890). Setting the existing
`DD_STEAM_CLIENT_ARCH=x86_64` selects `droiddeck-steam-x64` (x86-64 Steam under
FEX); the session's final argument log explicitly labels this path as
`x86-64 client under FEX` (lines 1828 and nearby). The device's actual selection is
**UNVERIFIED** until its current `session.log` and process command lines are inspected.
The default source path is native ARM64, so the reported `winedevice.exe` failure alone
does not establish which Steam client architecture was active.

The current Adreno-oriented CEF default is GPU compositing with ANGLE/Vulkan:
`-cef-force-gpu -cef-use-gl=angle -cef-use-angle=vulkan` (lines 1700-1704,
1760-1763). `DD_STEAM_SOFT_COMPOSITING=1` adds
`-cef-disable-gpu-compositing`; it does not necessarily disable GPU rasterization.
The separate `DD_VKBRIDGE` branch may set `-cef-disable-gpu` and
`-cef-disable-gpu-compositing`, based on its own RAM rule (lines 1769-1787).
These argument strings exist in DroidDeck's launcher source; whether the Steam build
bundled on this device recognizes every switch, and which process is actually compositing,
are **UNVERIFIED** without Steam's CEF log or `chrome://gpu`. No CEF setting was changed.

The session has existing memory-pressure collection in `droiddeck-session`:
`MemTotal`, `MemAvailable`, swap/zram, `/proc/pressure/memory`,
`/proc/vmstat`, and selected process RSS (roughly lines 1080-1198). This is not
frame-time instrumentation and is not a measurement of the user's Steam UI stall. The
reported 1.4 GB free at one capture is a snapshot, not proof of sustained memory pressure.
There is no new frame-time/RAM/LSE sampling code in this branch; adding it before P1 is
device-verified would mix diagnosis with a still-uncertain runtime change.

**Cheapest P3 verification after P1:** collect one default Steam session and one
session explicitly using the existing `DD_STEAM_CLIENT_ARCH=x86_64` game/session
environment setting, without changing CEF settings. Record Steam and `steamwebhelper`
`/proc/<pid>/cmdline`, each matching process's `/proc/<pid>/maps` entries for
`liblse_emu.so`, and the per-process `start` / `exit` / `traps=` /
`patched=` / `failed=` records in `lse_emu.log`. Compare UI navigation latency,
`MemAvailable`, process RSS, and whether the renderer/GPU process restarts. This
distinguishes native ARM64 Steam from x86-64 Steam under FEX before any CEF or scheduling
tuning is proposed. A lightweight frame-time metric can then be added with an A/B
baseline if the data still points to UI rendering rather than LSE or memory pressure.

### SM6115 / Adreno 610

No Adreno 610-specific defaults, driver selections, DXVK/VKD3D version restrictions, or
fallback changes are made here. The user's log establishes the KGSL model as
`Adreno610v1`, but the current session's Turnip device/driver version and a minimal
Vulkan feature/extension query have not been captured in this work. The 2026 issue reports
for Adreno 610 include different SoCs, driver variants, and in at least one case an
incorrect A8xx driver selection; those are not enough evidence to transfer a driver or
DXVK policy to SM6115.

**Cheapest P4 verification after P1:** capture the actual Vulkan physical-device
properties, extensions, and queried Vulkan 1.2/1.3 feature structs from the same Bionic
Turnip library used by the game, using a minimal query that does not request
`VK_KHR_display`. Then run a controlled D3D11 title with DXVK logging enabled and verify
the log names DXVK and records device/feature initialization. A DXVK failure before its
initialization is not a DXVK-version result. Keep existing versions selectable and do not
change the current default until those measurements exist.

### Build-time alternative (not shipped)

The current DroidDeck Bionic pack builder downloads pinned prebuilt Proton and FEX WCPs; it
does not compile either project from source. A fully baseline build therefore remains separate
work and is not included as a selectable tool in this branch.

For a Bionic Proton rebuild, The412Banner's Proton source build workflow uses the ARM64EC
build scripts and Android NDK. Its `configure.ac` exposes the per-architecture
`aarch64_CFLAGS` and `arm64ec_CFLAGS` variables; these are the configure-time targets to
set to an ARMv8-A baseline, for example
`-march=armv8-a -mtune=cortex-a57`, before configuring/building the matching layers.
For FEX, The412Banner's Nightlies workflow exposes CMake's `TUNE_ARCH` and `TUNE_CPU`
options; the A57 reference build selects a generic target baseline and Cortex-A57 tuning.
That recipe still needs to be applied to every Unix library and ARM64EC/Windows module that
ships in the WCP. It is not enough to compile only the APK-side launcher or the LSE library.

Run the new checker over the extracted output, including both
`lib/wine/aarch64-unix` and `lib/wine/aarch64-windows`, and the FEX DLL/UnixLib
directories, for example:

```bash
python3 tools/bionic-runtime/check_armv8_a.py --objdump llvm-objdump \
  extracted/files/lib/wine/aarch64-unix \
  extracted/files/lib/wine/aarch64-windows
```

The checker rejects `CAS*`, `CASP*`, `SWP*`, `LD{ADD,CLR,EOR,SET,SMAX,SMIN,UMAX,UMIN}*`
and matching `ST*` aliases in disassembled AArch64 ELF/PE modules. It is a build gate, not
proof of runtime compatibility; the complete output tree and all loaded modules must be
scanned. The resulting baseline Proton/FEX WCP, scanner output, manifest, and selectable tool
still need to be built and validated before this track can be called complete.

## Tests

`tools/tests/test_lse_emu.py` builds the library and a program that uses every LSE family
(`ldadd` in all four sizes, `ldclr`, `ldeor`, `ldset`, `swp`, `ldsmax`, `ldumin`, `casal`,
`caspal`) from four threads, and runs it under `qemu-aarch64 -cpu cortex-a57`:

- without the library the program dies with SIGILL
- trapping alone runs every form and keeps the threaded counters exact
- patching runs every form twice, so the second run goes through the generated stubs, both
  single threaded and with four threads
- condition flags survive a patched `ldumax`/`ldsmaxb`, and `caspal` returns the current pair
  on a mismatch
- without `LSE_EMU=1`, and on `-cpu neoverse-n1`, the library stays out of the way
- a SIGILL handler the program installs itself still runs for an unrelated `udf`

The patch tests cannot run on an Apple Silicon Mac in an amd64 Docker container: qemu-aarch64
there segfaults whenever code is written to an executable page after code on it has run, even
in a ten line program without the library. CI runs them on x86 hardware.

## Fixes over upstream

The vendored copy carries two fixes found in review, both in the patched stubs and the
emulation path:

- `LDSMAX`/`LDSMIN`/`LDUMAX`/`LDUMIN` stubs used `cmp`/`csel` and overwrote NZCV. They now
  save and restore it.
- `CASP` with a 64-bit pair returned the `ldxp` result on a mismatch without a store. A 128-bit
  `ldxp` is only single-copy atomic once a `stxp` succeeds, so a concurrent update could give
  one old and one new half. Both the trap path and the stub now store the loaded pair back on a
  mismatch and retry if that store fails, as libatomic does.

Patching replaces an LSE instruction with a `b` while other threads may be running it.
The architecture does not guarantee safe concurrent replacement for every instruction (including
`LDADD`), so patching is opt-in and defaults to `LSE_EMU_PATCH=0`. This avoids that specific
self-modifying-code race by keeping sites on the SIGILL emulation path, at the cost of speed.
It does not eliminate all signal-handler compatibility risks: direct raw `rt_sigaction` syscalls,
complex signal masks/flags, and applications that depend on exact kernel signal semantics still
need dedicated tests. The handler forwarding is not a complete substitute for kernel delivery.

## Testing on a device

On an ARMv8.0 phone or handheld (no `atomics` in `/proc/cpuinfo`):

1. Install the test APK and start a Steam session.
2. `session.log` should have `== cpu: no LSE atomics` and no `steam exited rc=132`.
3. In the default-mode run, check that `lse_emu.log` contains a `start` record for the
   affected PID and that the process remains on the trap path. While Steam is running, its
   `exit` record may not exist yet: either confirm a `no-patch` record for that PID, or exit
   Steam normally before checking that its `exit` record has a nonzero `traps=` value. Confirm
   there are no `patched` records. Summarise events with
   `cut -d' ' -f2 lse_emu.log | sort | uniq -c`.
   Then repeat with `LSE_EMU_PATCH=1` explicitly set in the session environment. Do not require
   `mprotect-failed` for a valid trap-path run: `no-arena` means arena allocation failed before
   `mprotect` was attempted, so it is inconclusive about the SDK restriction. Check that
   restriction separately using the controlled patchable site described above. `unhandled`
   means an instruction the library does not cover.
4. Compare UI responsiveness against an ARMv8.2 device, and note any `lse_emu: unhandled`
   lines in `session.log`.

## Still open

- Games. Proton 11 arm64 and Valve's FEX build need the same treatment. The preload reaches
  them when they inherit `LD_PRELOAD`, but pressure-vessel and static binaries can drop it,
  and FEX installs its own signal handlers with raw syscalls. An ARMv8.0 Proton build like
  Azkali's is the cleaner fix.
- In #380 the session first died with SIGILL in the app's own `wl-compositor` thread, inside
  `turnip-sdk36/vulkan.ad08XX.so`, which is the A8xx driver build loaded on an Adreno 610.
  Picking the 6xx/7xx Turnip fixed it, and Auto picks that build once the driver release list
  is loaded. Nobody has checked yet whether our bundled driver builds avoid LSE. The preload
  cannot help there because the compositor is a bionic thread in the app process.
- JIT code (anonymous memory) is never patched and always traps.
- If Valve starts requiring something past LSE, the library prints
  `lse_emu: unhandled pc=... insn=...` and the client crashes as before.
