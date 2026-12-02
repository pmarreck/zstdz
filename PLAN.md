---
purpose: Work-item tracker for zstdz (Zig-enabled fork of Facebook's zstd)
audience: both
maintained_by: agent
---

# PLAN

- [x] Reconcile prior telemetry, mutation, severity, and CI guidance; retain resource/dictionary distinctions, with no consumer routing changes or CI workflow reactivation (done 2026-12-02 17:58 EST; enclosing commit).
- [x] Add per-stream allocation callbacks and exhaust constructor/decode refusals, cleanup, reset, and independent-stream controls (done 2026-12-02 17:55 EST; enclosing commit; context: doc/error_telemetry.md).
- [x] Investigate corruption-location telemetry and record API tradeoffs and honest precision limits (done 2026-09-28 19:27 EDT; enclosing commit; context: doc/error_telemetry.md).
- [x] Implement in-stream telemetry first per Peter's answer, test chunk boundaries and EOF against stock zstd, and measure enabled/unused overhead (done 2026-09-28 19:27 EDT; enclosing commit; context: doc/error_telemetry.md).
- [x] Merge 77 upstream commits through facebook/zstd dev 01b7154f, preserving Zig packaging and baseline-CPU safeguards (done 2026-09-24 16:38 EDT; enclosing merge commit).
- [x] Refresh flake inputs to 2026-09-24, drop unsupported Intel macOS, and pass Linux package, smoke, corrupt-input, ISA, upstream CLI, seeded compression/streaming, legacy, and ASan/UBSan checks (done 2026-09-24 16:38 EDT; enclosing merge commit).

- [x] Fix flake ISA poisoning: `packages.default` built with native CPU detection → Garnix cache shipped AVX-512 code to Zen 2 consumers → SIGILL on corrupt-input decode path (`HUF_readDTableX1_wksp`). Fixed with `-Dcpu=baseline` in both flake build phases; added `checks.isa-baseline` (objdump denylist: ymm/zmm/mask regs) and a corrupt-input rejection test (`test_corrupt_decompression`, 8 fixtures) wired into `zig build test`. Reported by validate_gui 2026-07-06; completed 2026-07-06 ~09:15 AM EST.
- [x] Consider an aarch64 analogue of the ISA-baseline check. Answer: a useful guard needs feature-aware instruction analysis and a deliberately poisoned control; baseline ARM cross-compilation alone is not an ISA audit, and that guard remains an unimplemented coverage gap (consideration completed 2026-12-02 17:55 EST; enclosing commit).
- [x] Watch Garnix rebuild of yolo; confirmed `isa-baseline` + `default` checks GREEN on Garnix's AVX-512 builders for both 0a478bb and 953650e6. Caveat: the "All Garnix checks" *aggregate* hangs in_progress indefinitely (~3h observed) despite all sub-checks green — wind-down symptom; trust individual check contexts, never gate on the aggregate. (Garnix EOL 2026-07-15, Shopify acquisition.) Completed 2026-07-06 ~12:10 PM EST.
- [x] Replace the Garnix badge with Mechatron Prime and commit the Linux package, smoke-test, and ISA-check target manifest; existing push webhook verified active (done 2026-09-24 16:38 EDT; enclosing merge commit).
