# PLAN log

Completed PLAN.md items retired by plan-retire, oldest retirement first.

## Retired 2026-12-02

- [x] [PLAN] Refine `checks.isa-baseline` to permit platform-agnostic SIMD via runtime dispatch (Peter's directive): symbol allowlist for zstd's DYNAMIC_BMI2 family (`*_bmi2`, `*_fast_asm_loop`, `*_fast_c_loop`, HUF `_internal_fast` wrappers — all target-attributed + cpuid-gated), hard denial of vector regs AND post-baseline scalar mnemonics everywhere else (tzcnt exempt: rep-bsf compatible encoding). Differentially validated: baseline+allowlist=0, baseline−allowlist=774, poisoned lib=6405 violations (up from 3293 under the vector-only check). Completed 2026-07-06 ~11:45 AM EST.
