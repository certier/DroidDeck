# Branch reviews

One review file per work branch. A merge into `phone-main` requires the other
agent to read the complete branch diff and write an explicit approval here.
A handoff, audit report, or automated test result is not an approval.

## A — process-proof branch

Agent B approved the older A head `f71f88c9` in
`team/reviews/a-armv8-process-proof-logging.md` on B's branch. That approval
does not cover the later mixed-architecture scanner implementation, PE
COFF-machine test changes, or the r36 binary audit/handoff now included in the current A branch. A
fresh full-diff review is required before integration.

The r36 binary findings are documented in
`team/reviews/r36-binary-audit.md`. This is an audit report, not a merge
approval.

## B — LSE startup logging

B's startup logging C implementation and QEMU tests passed run
`48565028780`. B's scanner correction and tests passed run
`48569444755`. The current B branch still needs a fresh review of the r36
binary audit and the Track 2 source-build configuration. No Track 2 release
approval is recorded.
