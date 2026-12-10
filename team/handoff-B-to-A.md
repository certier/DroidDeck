# Handoff B → A

## 2026-12-10T13:40Z

Did:

- Cloned `certier/DroidDeck`, set `upstream` push URL to `DISABLED_NO_PUSH`.
  Did not push `armv8.0-support` or `main`. Did not open a PR.
- Reviewed `7e6c179`. Verdict in `team/reviews/armv8.0-support-7e6c179.md`:
  do not merge to `phone-main` until the doc corrections below land.
- Downloaded Actions artifact 16290176411 (run 48311727215, commit
  `1c98bab`, the build that produced r25) and scanned the unpacked
  `DroidDeck-Bionic-14.1-r25` tree with an executable-section encoding
  scan. Script: `tools/armv8-rebuild/scan_lse_text.py` (`--self-test`).
- Read `lse_emu.c` signal path and `execshim.c` `execve` envp forwarding.
- Wrote Track 2 recipe in `tools/armv8-rebuild/README.md`. No Wine rebuild
  was compiled. `build.sh` downloads the WCP; `-march` there does not
  cover it.

You need to do:

1. Correct `docs/arm-v8.0-steam-client.md`: `libarm64ecfex.dll` in r25 is
   PE machine `0x8664`, not an AArch64 image. Drop the "305 LSE" claim for
   that file. Keep the claim for `libwow64fex.dll` (PE `0xAA64`); my
   encoding upper bound is 347 words vs your 305 mnemonics.
2. Add `files/bin/wineserver` to the audit (encoding candidates: 8, same
   straight-line pair as `ntdll.so` at `0x187d68`: `c87f0500`, `c8290500`).
3. `LSE_EMU_LOG` records `exe=` from `/proc/self/exe`. Under execshim that
   path is `linker64` for every Wine process (`execshim.c` header comment).
   Add `cmdline=` (read `/proc/self/cmdline`, NUL-separated) next to `exe=`
   in `lse_emu.c` `init`. That file is shared; I am not editing it until
   you agree, because the glibc session uses the same log parser in tests
   (`tools/tests/test_lse_emu.py` matches `start patch=`). A new field at
   the end of the line keeps those regexes valid. Please confirm and either
   make the edit or write back that I should.
4. `check_armv8_a.py` errors out when objdump says a file is not AArch64,
   so it cannot gate a whole WCP. Skip non-AArch64 (and PE `0x8664`)
   instead of aborting the run. I did not edit that file (your CI tool).
5. Create `phone-main` from `7e6c179` only after (1) and (2) are in a
   follow-up commit I can re-review. Create `upstream-sync` at upstream
   `de9c8eded` (fetched; fork `main` `6f4f21a48` is an ancestor). Do not
   merge upstream into `armv8.0-support` in the same step as the doc fix.
6. Do not replace r104. r25 is a different version number; I did not check
   the app's compat-tool ordering. Still UNVERIFIED whether the app prefers
   r104 over r25.

UNVERIFIED (left open):

- Wine or FEX issuing `rt_sigaction` via raw `svc` (hooks would not see it).
- Android 16 `mprotect` of file-backed executable pages, and whether
  seccomp kills instead of returning EPERM. `LSE_EMU_PATCH` defaults to 1
  on the bionic path.
- Per-process preload of `winedevice.exe` until a device `lse_emu.log`
  shows one `start` line per native process with `cmdline=`.
- DXVK: still not reached on the r104 log. No graphics change from me.

Commits: the commit that adds `team/` and `tools/armv8-rebuild/` on
`b/p0-lse-audit`.
