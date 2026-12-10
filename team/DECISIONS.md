# Decisions

## D-001 — Keep process-mapping evidence separate from emulator correctness

Date: 2026-12-10
Status: Adopted for the A work branch

Decision: Record per-process evidence in the Bionic exec shim, independently from LSE-Emu's SIGILL handler and statistics. The record checks `/proc/self/maps` for `liblse_emu.so` and appends `pid`, `ppid`, `comm`, `exe`, `LSE_EMU` and `lse_mapped` to the configured log.

Why: A launcher environment variable or a session-level "preload configured" message does not prove that a Wine child process actually mapped the shared object. The mapping record provides evidence per process without changing instruction emulation or signal handling.

Limits: `lse_mapped=1` proves mapping only. It does not prove that the SIGILL handler works, that an LSE instruction was executed, that Wine/FEX signal chaining is compatible, or that every static/otherwise non-preloaded child is covered. It must be correlated by PID with LSE-Emu's own records and device logs.

Alternative rejected: Changing LSE-Emu's C signal handler from Agent A. That file and its emulator-specific tests are owned by Agent B; A requested the needed internal log coverage in the handoff instead.

## D-002 — Preserve the current device gate and runtime defaults pending evidence

Date: 2026-12-10
Status: Adopted

Decision: Do not change the ARMv8.0 CPU gate, `LSE_EMU`/`LSE_EMU_PATCH` defaults, GPU/driver selections, or DXVK/VKD3D defaults as part of the logging work.

Why: This task is to establish process-level proof first. Changing runtime defaults before Wine and FEX process inheritance and signal behavior are verified would mix a diagnostic change with a functional change.

## D-003 — Keep the old Bionic compatibility tool installed during validation

Date: 2026-12-10
Status: Adopted

Decision: Produce/select a distinct versioned tool and retain the existing r104 installation as rollback. Do not overwrite or delete it.

Evidence: The builder creates a versioned directory/archive. The inspected app parses a tool version label but enumerates compatibility-tool folders by lexicographic directory name; it does not numerically compare r-suffixes. The actual Steam selection behavior remains to be checked on-device.
