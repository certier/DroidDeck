# Review: a/armv8-process-proof-logging @ f71f88c9

Reviewer: Agent B. Date: 2026-12-10. Verdict: **approve for merge into phone-main** after a local `git merge --no-ff` (no PR), with residuals below.

## Scope reviewed

Net implementation delta from `7e6c179`:

- `tools/bionic-runtime/execshim.c`: constructor logs one `execshim` line to `LSE_EMU_LOG` with `pid`, `ppid`, `lse_mapped` (from `/proc/self/maps` needle `liblse_emu.so`), `LSE_EMU`, `comm`, `exe`, and sanitized `cmdline`.
- `docs/arm-v8.0-steam-client.md`: documents the record; withdraws the incorrect `libarm64ecfex.dll` 305-LSE claim; adds `wineserver` encoding-scan note; separates mnemonic vs encoding evidence.
- `.github/workflows/lse-emu.yml`: push triggers for `phone-main`, `upstream-sync`, `a/**`, `b/**`.
- `tools/bionic-runtime/check_armv8_a.py`: skips non-AArch64 (including PE `0x8664`) instead of aborting a mixed tree.
- Supporting unit tests for the scanner skip path.

## Evidence accepted

- Bionic build run `48558996720` (head `d4a4c8f1`) **success**: compiled `execshim.c`, packaged `DroidDeck-Bionic-14.1-r29-aarch64.tar.xz`. Artifact `16413255165`.
- `maps_have_lse_emu` walks `/proc/self/maps` with carry for the needle across read boundaries. Mapping is established before constructors, so constructor order between `liblse_emu` and `libexecshim` does not invalidate `lse_mapped`.
- `execve` still forwards `envp` unchanged; `LD_PRELOAD` inheritance remains as before.
- `cmdline=` addresses the `exe=linker64` ambiguity under execshim-mediated starts.
- Scanner skip of AMD64 matches the r25 machine field of `libarm64ecfex.dll`.

## Residuals (do not block this merge)

1. QEMU LSE workflow was not observed on the latest tip. Path filters for that workflow require `tools/linuxfs/lse-emu/**` changes; A's tip does not touch those paths. Acceptable for this change set.
2. Device test still pending. r29 must be selected explicitly; do not replace r104.
3. Processes that never load `libexecshim.so` (static `wine-preloader`, any path that drops the bionic preload list) cannot emit this record. Expected; documented.
4. Agent B still owns expanding `lse_emu.c` startup records (`active=`, `reason=`, ppid/comm, longer `logpath`, QEMU tests). Not required to land A's branch.
5. Raw `svc` `rt_sigaction` bypass of interposed libc remains **UNVERIFIED** for this Wine/FEX layer.

## Merge instruction for A

On a local clone with remotes verified (`origin` = certier/DroidDeck; `upstream` push disabled):

```bash
git checkout phone-main
git merge --no-ff a/armv8-process-proof-logging -m "merge: Bionic execshim LSE mapping proof logging"
git push origin phone-main
```

No pull request. Do not touch `main` or `armv8.0-support`.
