# Baseline metrics

Measured on this PC, 2026-11-15, branch `optimize` at the safety-net commit `a83565d` (code identical
to `5d8b8ca`). Each timing is the median of three runs; all three values are given.

## Results of build, tests and lint

| Check | Result |
|---|---|
| Calculator app build (STEPS=1, CE toolchain v15.0) | builds, 85 compiler warnings, bias and carry checks pass |
| Host binary build | builds |
| Factoring suite `run_factor_tests.sh` | 31 passed, 0 failed, 0 known-wrong |
| Behaviour goldens `opt/run_golden.sh` | 10 passed, 0 failed (stable over repeated runs) |
| `run_mathedit_tests.sh` | 227 cases + 200,000 fuzz steps, 0 failed |
| `run_tiinput_tests.sh` | 266 passed |
| `factor_able/run_able_tests.sh` | 154 passed |
| `run_mathinput_tests.sh` | **fails at baseline**: does not build with gcc 16 (`-Werror=missing-field-initializers`); with the warning relaxed, 1 of 32 cases fails. Not a regression later |
| Lint | the project has none |

## Size (priority 1)

| Metric | Value |
|---|---|
| Packed app `_DEMO.bin` | **2,837,159 B** |
| `.text` (code + read-only data) | 2,836,214 B; `.data` 348 B; `.bss` 12,345 B |
| Flash limit (43 pages) | 2,818,045 B: **19,114 B over** in this build |
| Upstream `68cddf6`, same recipe | 2,830,855 B (12,810 B over) |
| Added by the factoring expansion | **+6,304 B** |
| AppIns pieces | 44 |
| `steps.cc` (attributed symbols) | 204,226 B |
| `answer.cc` | 78,829 B |
| `analyze.cc` | 29,544 B |
| `focus_steps.cc` | 10,974 B |
| Factoring functions in `steps.cc` | 20,292 B |
| With the v14 flags (what the makefile picks by mistake on Windows) | 3,154,215 B: a trap, not the baseline |

The build is deterministic: the same tree gives the same SHA-1 (`6ad8bcbd34ed...`). A change is
measured as the difference of `_DEMO.bin` sizes between two clean builds; one byte is resolvable.

## Speed (priority 4)

| Metric | Runs | Median |
|---|---|---|
| Calculator app clean build | 40 s, 40 s, 41 s | 40 s |
| Factoring suite | 50,481 / 50,882 / 51,309 ms | 50.9 s |
| 732 calculus problems, steps, 4 at a time (wall) | 12,160 / 12,679 / 12,169 ms | 12.2 s |
| Time inside `steps_of`, summed over the 732 | 2,851 / 2,771 / 2,808 ms | 2.8 s (3.8 ms each) |
| 40 factoring problems, one after another | 1,112 / 1,083 / 1,117 ms | 1.1 s (28 ms each, mostly process start) |
| `run_mathedit_tests.sh` (build + run) | 2,407 / 2,588 / 2,541 ms | 2.5 s |

No hot path shows up on the PC. Calculator timings: **not measurable here** (no ROM for the emulator).

## Memory (priority 2)

**Not measurable here.** The calculator's heap can only be observed in the emulator (ROM needed);
the host driver's heap options need AddressSanitizer, which MSYS2 gcc lacks. Static memory of the
app (`.bss` + `.data`): 12,693 B, the only memory number available.

## Duplication / size of source (priority 3)

| Metric | Value |
|---|---|
| Own source lines (`src/*.cc`, `*.c`, `*.h`, without giac, tommath, ustl) | about 34,000 |
| `steps.cc` | 4,477 lines |
| Factoring section of `steps.cc` | 347 lines (upstream 230) |
| Repeated call patterns in `steps.cc` | 46 `PL(`, 40 `ev(expand(`, 16 `is_zero(normal(` or `is_zero(ratnormal(`, 13 `symbolic(at_equal,makesequence(` |
