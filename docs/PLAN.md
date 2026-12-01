# Plan: factoring expansion

Integration branch: `factoring-expansion` (from upstream `68cddf6`). Read `docs/CODEBASE_MAP.md` and
`docs/REUSE_LEDGER.md` first.

## 0. Where the brief and the codebase disagree

| Brief assumed | Reality | What the plan does |
|---|---|---|
| FlowCE lacks most of these methods | For **one variable** it already has GCF (with sign and x^k), x²+bx+c, the ac method finished by grouping, perfect squares, difference of squares, sum/difference of cubes, cubic grouping, GCF-then-recurse, and "prime" messages | No rewrite. Tasks 3, 4 and 6 of the brief become "lock with tests, then extend". The new work is **several variables** and **general 4-term grouping** |
| Each strategy can be a separate module with its own owner | All factoring is ~230 lines of one file, `src/steps.cc`, sharing static state and helpers, written for flash size. Splitting it per strategy would be a parallel structure the codebase does not have | "No two workers edit the same file" is kept by making the `steps.cc` tasks a **serial chain** (one owner at a time), while everything that is not `steps.cc` runs in parallel with it |
| A UI needs wiring for new steps | Rendering is rule-driven: a step with an `R_F*` rule and template `"A"` renders with no display change. The only UI change is the text gate `alg_able()` that refuses `factor(` with more than one name | `ui-integration` is a small gate change in `focus_steps.cc`, nothing else |
| `trinomials-a1` and `trinomials-ac` are separate tasks | One function, `trinomial()`, does both, and ac already ends with grouping | Merged into one task, `trinomials` |
| Project test and lint commands exist | No lint. Step tests have no expected-output files; the author's scripts assume WSL Ubuntu and his paths | New tasks `host-env` (build the host binary on this PC) and `harness` (goldens + checker) come first |
| "Build and run the app" | The app is a TI-84 Plus CE binary: needs CEdev, and to run it CEmu plus a calculator ROM. None are on this PC | Flow tests use the **real steps screen code** drawn off screen by the host binary (`-V`). The calculator build and emulator run are an open item for the user (section 6) |
| tmux drives the workers | tmux 3.8 exists in `C:\msys64` but hangs when called from Git Bash; it works from MSYS2's own bash | The orchestrator calls tmux through `C:\msys64\usr\bin\bash.exe -l <script>`, hidden (no windows) |

## 1. Scope

In, with steps for each:

1. **GCF**: number, variable and multi-variable (`6x²y+9xy²` → `3xy(2x+3y)`), negative leading term.
2. **Grouping**: any 4-term polynomial in one or two variables; signs; when the pairing as written
   fails, the other pairings are tried and a "rearrange the terms" line is shown.
3. **x²+bx+c** (exists) and its two-variable form `x²+bxy+cy²`.
4. **ax²+bx+c** by the ac method finished with grouping (exists) and `ax²+bxy+cy²`.
5. **Special patterns**: difference of squares, perfect square trinomials, sum/difference of cubes
   with monomial terms (`4x²−9y²`, `4x²+12xy+9y²`, `8x³+27y³`).
6. **Combined**: GCF first, then recurse into each factor until it ends where giac's `factor` ends.
   Irreducible input is reported as such.

Out (unchanged behaviour): three or more variables beyond the GCF step, non-integer exponents,
decimals, factoring over radicals beyond today's quadratic-formula case, grouping of 6+ terms. For
these the screen keeps saying "No steps for this one".

Kept invariant from upstream: **steps are shown only if they end at giac's answer** (same number of
non-constant factors, product equal to the input). No partial factorings.

## 2. Step data contract (frozen before any worker starts)

FlowCE's existing format, unchanged: `struct step_t { rule, depth, rel, a, b, c, v }` (`steps.h:10`).

For a factoring step:

- `rule`: one of `R_FGCF, R_FDSQ, R_FSUMC, R_FDIFC, R_FPSQ, R_FTWO, R_FSPLIT, R_FGROUP, R_FQUAD,
  R_FROOT, R_FPRIME, R_FPRIME2`, or `R_ALINE` for a continuation line. One addition is allowed:
  **`R_FREORD`** "Rearrange the terms" (template `"A"`), appended after `R_FPRIME2` in the enum and
  at the same place in `RULES[]`. No other new rule without asking.
- `a`: the line. Either an equation `gen` (`symbolic(at_equal, lhs, rhs)`), or a text line from
  `PL()`/`line()`. `b`, `c`: unused (0). `rel`: 0. `v`: the main variable `X`. `depth`: `depth_`.
- Written only through `S()` / `PL()` / `whole()`.

Line shapes (what the checker accepts):

| Shape | Example | Must hold |
|---|---|---|
| Identity chain | `x^2-4=x^2-2^2=(x-2)*(x+2)` | every side expands to the same polynomial |
| Facts | `(-2)*(-3)=6,(-2)+(-3)=-5` | each comma-separated equality is true arithmetic |
| Roots (`R_FQUAD` and its continuation) | `x=(3±sqrt(5))/2` | not checked by expansion; the following identity line is |
| Bare polynomial (`R_FPRIME*`) | `x^2+9` | equals the input (or the factor it names) |

Chain rules:

1. The left side of an identity line is the input polynomial or one factor of the current product.
2. After a strategy replaces a factor, and the product has other factors, a `whole()` line shows
   `input = product so far`.
3. The last product equals the input and has as many non-constant factors as `_factor(input)`.
   Otherwise `steps_of` returns false and **no** step is shown.
4. An irreducible input gives exactly one step, `R_FPRIME` or `R_FPRIME2`.
5. Strategy order: GCF → by term count (2: squares, cubes; 3: perfect square, two numbers, ac,
   formula; 4: grouping) → rational root; then each new factor again.

Several variables: `X` is the main variable; a coefficient in `X` may be a monomial in the other
names. The helpers are extended for that (ledger); nothing else in the contract changes.

## 3. Tasks

Ownership is exclusive. A worker edits only its files; everything else is read-only for it.

| # | Task | Owns | Depends on | Wave |
|---|---|---|---|---|
| T1 | `host-env` | `tools/hostgiac/Makefile`, `tools/hostgiac/build.sh`, `tools/hostgiac/driver.cc`, `ustl/utf8.h` | — | 0 |
| T2 | `harness` | `tests/host/run_factor_tests.sh`, `tests/host/factor/**`, `tools/hostgiac/factorcheck.py` | T1 | 1 |
| T3 | `verification` (part 1: generator and corpora) | `tools/hostgiac/gen_factor.py`, `tools/hostgiac/corpus_factor_*.txt` | T1 | 1 |
| T4 | `ui-integration` | `src/focus_steps.cc` | T1 | 1 |
| T5 | `core-gcf` | `src/steps.cc` | T1, T2 | 1 (starts once T2's goldens are merged) |
| T6 | `grouping` | `src/steps.cc` | T5 | 2 |
| T7 | `trinomials` | `src/steps.cc` | T6 | 3 |
| T8 | `special-patterns` | `src/steps.cc` | T7 | 4 |
| T9 | `pipeline` | `src/steps.cc` | T8, T4 | 5 |
| T10 | `verification` (part 2: full run, render check, README) | `README.md`, `tests/host/factor/render/**`, its files from T3 | T9 | 6 |

`src/steps.h` is frozen (no owner): the contract needs no change to it.

### T1 host-env
Make upstream's host build work on this PC (MSYS2 gcc 16, no sanitizer runtime) without changing it
on Linux: `-D_GNU_SOURCE`; the sanitizer includes and calls in `driver.cc` under
`#ifdef __SANITIZE_ADDRESS__`; `SAN` overridable (already is); the `bsr` operand in `ustl/utf8.h:42`
cast to `uint32_t` (16-bit `wchar_t` on MSYS; no effect on the calculator, the block is x86-only).
**Accept:** from MSYS2 bash, `SAN= bash tools/hostgiac/build.sh worktree` builds with no
out-of-repo patching; `hostgiac-worktree -S -e "factor(x^2-5x+6)"` prints the two baseline steps;
`-V` writes the `.ppm` files; `-S` output for the 20 probe problems is byte-identical to
`.orch/baseline/steps_probe.txt`.

### T2 harness
`tools/hostgiac/factorcheck.py`: runs a corpus through `-S`, parses the lines by the contract's
shapes, and verifies them **with a second evaluation that does not use `steps.cc`** (the host
binary's plain evaluator: `normal(lhs-(rhs))` is 0; last product against `factor(input)`).
`tests/host/run_factor_tests.sh`: builds nothing, takes the binary path, runs (a) goldens in
`tests/host/factor/golden/*.txt` (problem + exact expected steps), (b) the checker on every corpus,
prints PASS/FAIL per case and a summary, exits non-zero on failure (the convention of the other
`tests/host/run_*` scripts). Goldens are first captured from **upstream behaviour** for one-variable
problems: this is the regression lock.
**Accept:** on the unmodified engine: all goldens pass; the checker passes the one-variable corpus
and reports the multi-variable probes as "NO STEPS" (not as failures of the script); a deliberately
corrupted step line makes it fail (self-test included).

### T3 verification, part 1
`tools/hostgiac/gen_factor.py` in the style of `gen_problems.py` (seeded, `--family`, `--n`,
deterministic, textbook-sized numbers), building problems **from chosen factors multiplied out**, so
the expected factorization is known without the engine. Families: gcf (number, variable,
multi-variable, negative lead), grouping (cubic, other degrees, two-variable, shuffled term order),
a1, ac, dsq, psq, cubes, combined (gcf × any), prime, repeated factors, zero coefficients, large
coefficients, fractions. Corpora written as `corpus_factor_<family>.txt` with a `# expect:` tag per
line (`steps` or `nosteps-ok`).
**Accept:** same seed → same file; ≥ 40 problems per family; every generated problem's expected
factors multiply back to it (self-check in the script); no dependency on `steps.cc`.

### T4 ui-integration
`alg_able()` in `focus_steps.cc`: `factor(` with several names is offered steps; `solve(` keeps the
one-name rule; decimals and `/` or `^` before a letter stay refused. Nothing else in the file.
**Accept:** a table of typed lines → offered/not offered in `tests/host/factor/able_cases.txt`
(driver `-V` returns "no steps" vs stops); every line that was offered before is still offered;
`solve(x+y=3,x)` unchanged.

### T5 core-gcf
`factor_steps`, `fac_steps`, `nfactors`: several names, main variable, monomial GCF over all names,
sign of the leading term, the check against giac for several names.
**Accept:** `6x^2*y+9x*y^2` → one `R_FGCF` step `=3*x*y*(2*x+3*y)` (or giac's order), `[ok`;
`-4x^2*y-8x*y` factors out `-4xy`; `2x+4y` → GCF 2; all T2 goldens unchanged; checker passes on
`corpus_factor_gcf.txt`.

### T6 grouping
`grouping`, and its call in `ffac`: any four terms, pairings (1,2)(3,4), (1,3)(2,4), (1,4)(2,3) in
that order, `R_FREORD` line when not the first, a negative common factor pulled from the second
group (`…−3(x+2)`), two variables.
**Accept:** `x*y+2x+3y+6`, `x^5+x^3+x^2+1` (first step), `x^3-2x^2-9x+18`, `a*x+a*y-b*x-b*y`,
`x*y-6+2y-3x` (needs re-ordering) give checked steps; the ac method's grouping lines are
byte-identical to the goldens; checker passes on `corpus_factor_grouping.txt`.

### T7 trinomials
`trinomial`, `pair_for` use: `x²+bxy+cy²` and `ax²+bxy+cy²`; one-variable output unchanged.
**Accept:** `x^2+5x*y+6y^2`, `6x^2+7x*y-3y^2`, `x^2-x*y-12y^2`; goldens for a1/ac unchanged; `x^2+x+1`
still `R_FPRIME`; checker passes on `corpus_factor_a1.txt`, `_ac.txt`.

### T8 special-patterns
`root_of`, `two_terms`, the perfect-square branch of `trinomial`: monomial terms.
**Accept:** `x^2-y^2`, `4x^2-9y^2`, `x^4-y^4` (two rounds), `4x^2+12x*y+9y^2`, `8x^3+27y^3`,
`x^3-8y^3`; `x^2+y^2` → does not factor; goldens unchanged; checker passes on `_dsq`, `_psq`,
`_cubes`.

### T9 pipeline
`ffac`/`fac_steps` as a whole after T5-T8: combined problems end at giac's answer; prime reporting
for several names; no dead code left from the chain (anything replaced is deleted); `fac_part` and
`eq_factor` callers (`solve` of degree ≥ 3, factor-and-cancel, partial fractions, inequalities)
unchanged.
**Accept:** `2x^3*y-8x*y^3` → GCF, then difference of squares; `3x^3+6x^2-27x-54`;
`-2x^4+32`; `x^6-64`; checker passes on `corpus_factor_combined.txt`, `_prime.txt`, and on every
other corpus; goldens for `solve(x^3-6x^2+11x-6=0,x)`, `propfrac`, `partfrac` unchanged;
`tools/dev/steps_size.py`-style line count of the factoring section reported.

### T10 verification, part 2
Full run of every corpus through the checker; the upstream calculus corpora through `stepsrun.sh`
before/after (same "with steps" counts); `-V` render of one problem per strategy plus two combined
ones, converted to PNG and looked at; README "What's new" entry and a "Factoring steps" section with
the run instructions for this PC.
**Accept:** 0 checker failures; 0 golden diffs; counts table in `.orch/done/verification.md`.

## 4. Order and merges

```
T1 ─┬─ T2 ── T5 ── T6 ── T7 ── T8 ── T9 ── T10
    ├─ T3 ───────────────────────────────┘ (corpora used from T5 on)
    └─ T4 ─────────────────────────────┘
```

Each task: its own worktree `../wt/<task>` on branch `<task>`, review of
`git diff factoring-expansion...<task>` against the ledger, full host tests in that worktree, merge,
then rebase of the worktrees still open. The `steps.cc` chain always starts from the merged result
of the previous link.

Host binaries: one build directory per worker (`HG_BUILD=~/hostgiac-<task>`), seeded with a copy of
the baseline objects so that only the changed files recompile.

## 5. Baseline (2026-11-12, this PC, upstream `68cddf6`)

| Check | Result |
|---|---|
| `tests/host/run_mathedit_tests.sh` | PASS: 227 cases, fuzz 200000 steps, 0 failures |
| `tests/host/run_tiinput_tests.sh` | PASS: 266 cases |
| `tests/host/run_mathinput_tests.sh` | **Does not build** with gcc 16 (`-Werror=missing-field-initializers`, `test_mathinput.cc:940`). With that warning not fatal: **1 of 32 cases fails** ("operators and spacing", line 421, 38 != 36). Pre-existing, not factoring; left alone and tracked as a known baseline failure |
| Host giac (`build.sh worktree`) | Builds only with three out-of-repo workarounds (T1 makes them unnecessary) |
| Factoring steps, 12 one-variable probes | all `[ok`, as in CODEBASE_MAP section 3 |
| Factoring steps, 8 multi-variable / general-grouping probes | all `NO STEPS` (the gap this plan closes) |
| Steps screen off-screen render (`-V`) | works: 3 stops for `factor(6x^2+7x-3)` |
| Calculator app build, emulator | **not run**: no CEdev, no WSL, no ROM |

## 6. Open items for the user

1. **Calculator build.** Nothing here can produce or run `FlowCE.b84`. Until CEdev is installed
   the flash-size limit (43 pages) is unchecked; with CEmu and a ROM the on-device flow could be
   tested too. Without them, "build and run the app" is covered only by the host render.
2. **Two-variable scope.** The plan extends trinomials and special patterns to two variables
   because a multi-variable GCF otherwise leaves a remainder with no steps. Say so if you want
   one-variable-only for those.
3. `run_mathinput_tests.sh` fails at baseline for a reason unrelated to this work.
