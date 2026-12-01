# Optimization results

Branch `optimize`. Before: the safety-net state (`a83565d`, code of `5d8b8ca`). After: `b0ff205`.
Measured the same way as `docs/BASELINE_METRICS.md` (same PC, same toolchain, medians of three runs).

## Before and after

| Metric | Before | After | Change |
|---|---|---|---|
| Calculator app `_DEMO.bin` | 2,837,159 B | **2,821,447 B** | **-15,712 B (-0.55%)** |
| ... against upstream `68cddf6` (2,830,855 B, same recipe) | +6,304 B | -9,408 B | the factoring expansion now costs no flash |
| ... against the 43-page limit (2,818,045 B) in this PC's build | 19,114 B over | 3,402 B over | see "Not certified" |
| AppIns pieces | 44 | 44 | none |
| `src/steps.cc` lines | 4,477 | 4,537 | +60 (helper definitions, the template table) |
| Factoring suite (wall) | 50.9 s | 48.9 s (48.3 / 48.9 / 56.0) | within noise |
| 732 calculus problems, steps (wall) | 12.2 s | 13.0 s (13.0 / 13.0 / 13.5) | within noise (process start dominates) |
| ... time inside `steps_of`, summed | 2,808 ms | 2,708 ms (2,714 / 2,666 / 2,708) | -3.6%, not claimed as a gain |
| 40 factoring problems, one after another | 1,112 ms | 1,030 ms (982 / 1,070 / 1,030) | within noise |
| Calculator app clean build | 40 s | 40 s | none |
| Memory, calculator speed | not measurable | not measurable | not optimized |

## Behaviour

| Check | Before | After |
|---|---|---|
| Behaviour goldens `tests/host/opt/run_golden.sh` | 10 passed | 11 passed (the same 10 identical; `steps_apps` added from unmodified code before any change) |
| Factoring suite | 31 passed, 0 failed, 0 known-wrong | same |
| `run_mathedit_tests.sh` | 227 + fuzz, 0 failed | same |
| `run_tiinput_tests.sh` | 266 passed | same |
| Steps gate table | 154 passed | 495 passed (341 lines added from unmodified code; the 154 unchanged) |
| `run_mathinput_tests.sh` | fails at baseline (does not build on gcc 16) | same, not a regression |
| Independent review (fresh reviewer, no context) | | **no behaviour change found**: 462 changed line pairs rewritten back to their originals mechanically, 0 differing; about 2,050 new inputs run through the old and the new binary in up to five modes, identical except the source path inside a giac assertion message that both binaries print. Report: `docs/review/OPT_REVIEW.md` |

No public header, output, message, file format, driver option or build flag changed.

## What changed

`src/steps.cc` (15 commits, -15,472 B):

| Change | Saved |
|---|---|
| Small `NOINL` helpers for call sequences repeated across the file: `ev(a*b)`, `ev(a+b)`, `ev(a-b)`, `ev(a/b)`, `ev(-x)`, `ev(expand(x))`, `normal`/`ratnormal` with the context, `is_zero(normal(x))`, `symbolic(at_x, makesequence(a,b))`, `subst`, sign and degree tests (about 450 call sites) | 10,064 B |
| `S(rule, a)` overload instead of passing a literal 0 (87 sites) | 2,640 B |
| giac's constants `zero`, `plus_one`, `plus_two`, `minus_one` instead of fresh temporaries (73 sites) | 1,648 B |
| Rule table: a 1-byte template index per rule instead of a pointer | 368 B |
| `negp`, `qline` in the factoring section | 240 B |
| Three `subst` calls with lists restored to giac's own overload (review finding; also smaller) | 512 B |

`src/focus_steps.cc` (2 commits, -240 B): one `names()` scan for `alg_able` and `one_name`; one
`refused()` table with a mask per entry for the three lists of refused substrings.

## Deliberately not done

- `size-answer`, `size-analyze` (plan items 5 and 6): `answer.cc` and `analyze.cc` are also compiled
  into the KhiCAS + Flow build, which cannot be built or tested on this PC.
- Everything in the console, menus, catalog, graph, statistics, editor, allocator, fonts: their
  behaviour cannot be pinned here.
- Compiler and linker flags, memory work, speed work: no measurement to justify them.
- Rejected by the worker after measuring: helpers for `subst(...,true)`, `is_strictly_greater`,
  `_factor`, `expand` (under 100 B each); a `pow` helper (two overloads, could change results);
  computing `fvars()` once and normalizing once in `factor_steps` (would change the number and
  order of giac calls); a second index table for the formula column (about 100 B for an extra
  lookup); restructuring `ssteps`, `lsteps`, `app_` (no repeated block large enough).

## Not certified

- **"Fits on the calculator."** This PC's build of upstream's own commit is 12,810 B over the
  43-page limit although upstream's release fits, so this toolchain build runs at least 12.8 KB
  larger than the author's. In this build the app is still 3,402 B over. Relative sizes are exact;
  the absolute fit must be checked with the author's toolchain.
- **Anything on a calculator or emulator.** Not run. Calculator-only aspects of the change: more
  small call frames (stack depth), clang's argument evaluation order against gcc's on the host,
  timing.
- **Other build variants** (KhiCAS + Flow, units, TI look, French): not built. The changed files
  `steps.cc` and `focus_steps.cc` are compiled only in the steps build.

## Review by hand

1. The helper block at the top of `src/steps.cc` (`evm`, `eva`, `evs`, `evq`, `evn`, `evx`, `ratn`,
   `nrm`, `zn`, `zr`, `spos`, `npos`, `dnm`, `nmr`, `ab`, `evf`, `sub`, `degx`, `SYM`, `SYM2`,
   `SYMV`): short names, each a one-line wrapper; whether they read well is a matter of taste.
2. `tr_basic` has a local `bool zero` that shadows giac's `zero`: harmless today, a trap for a
   later edit.
3. Upstream bug met during the review, not caused by this work and not fixed: `propfrac(5)`,
   `propfrac(1/x)`, `propfrac((x^2+1)/(x^2+1))` and `sum(sin(n*pi)/n,n,1,inf)` abort the PC test
   binary on a giac bounds assertion (old and new alike).

## Round 2 (release toolchain)

Measured with the CE toolchain nightly (2026-11-08), the toolchain upstream builds releases with.
Start: `optimize` with the Algebra 2 steps merged (`27a3f65`). After: `8bef2b4`.

| App | Before | After | Change | Room under the 43-page limit |
|---|---|---|---|---|
| FlowCE | 2,790,775 B | **2,782,695 B** | -8,080 B | 35,350 B |
| KhiCAS + Flow | 2,785,431 B | **2,783,687 B** | -1,744 B | 34,358 B |

- `analyze.cc` (-1,744 B in both apps): helpers for report rows, `x op value` text, limits, giac's
  settings save/restore. A new golden set pins 194 more `analyze(f)` functions, made from the
  unmodified code before the change.
- `answer.cc` (-6,336 B in FlowCE): helpers for eval/normal/ratnormal/subst/evalf/derive, the
  "is u(list of n)" test, sums and products of a list, two-argument giac commands. The eight
  functions KhiCAS + Flow links from this file were kept as before (the helpers cost it bytes).
  Two `subst` calls with lists kept giac's own overload. No function in the file takes its own
  context, so the helpers' global context is the one every call used.

Checks after both merges: behaviour goldens 12/12, factoring 33/33, mathedit 227, tiinput 266,
gate 495; both apps `[build] OK`. Speed: not measurable here (no calculator ROM); no change adds
work at run time. Not on a device or emulator.
