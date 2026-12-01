# FlowCE codebase map (for the factoring expansion)

Source: `https://github.com/tommyb3ll/FlowCE` at `68cddf6` (main, FlowCE 2.4), submodule `src/giac`
at `054c86b` (`tommyb3ll/ti-ce-giac`). Fork branch: `factoring-expansion`. All line numbers below are
for that commit.

## 1. What it is

A computer algebra system for the **TI-84 Plus CE** calculator (eZ80, 24-bit ints, 32-bit floats),
forked from KhiCAS. giac computes every answer; FlowCE adds a 2D editor, textbook-form answers and a
**steps screen** that explains an answer rule by rule. It is not a web app: there is no
JS/LaTeX/KaTeX layer. Math is drawn by FlowCE's own layout code from giac's printed text.

| | |
|---|---|
| Language | C++14 (`-fno-rtti`, no exceptions, uSTL instead of libstdc++: `#define std ustl`), some C |
| Target build | CE toolchain (CEdev v14.2, or v15 = clang 19) via `makefile` + `app_tools/makefile`; `STEPS=1` gives FlowCE.b84 (`-DFLOWCE_STEPS`) |
| Size limit | the app must fit 43 flash pages (`0x2AFFFD` B); `tools/dev/wsl_build.sh` fails the build above it. Code is written for size (`-Oz`, `NOINL`, shared helpers) |
| Host build | `tools/hostgiac/build.sh worktree` → `~/hostgiac/bin/hostgiac-worktree`: giac + `steps.cc` + `answer.cc` + `focus_steps.cc` for x86-64 (`-DHOSTGIAC -DTICE`) |
| Lint | none. Host unit tests compile with `-Wall -Wextra -Werror`; that is the only static gate |
| CI | `.github/workflows/build.yaml` is KhiCAS's, kept "for reference", manual only. `pages.yml` publishes the installer site |

### Commands

| What | Command | Needs |
|---|---|---|
| Host unit tests | `bash tests/host/run_mathinput_tests.sh`, `run_mathedit_tests.sh`, `sh run_tiinput_tests.sh` | g++ |
| Host giac | `bash tools/hostgiac/build.sh worktree` | g++, make, patch (upstream: WSL Ubuntu 22.04 + ASan) |
| Steps of a problem, as text | `hostgiac-worktree -S -e "factor(x^2-5x+6)"` | host giac |
| Steps of a file of problems | `tools/hostgiac/stepsrun.sh <file> [out]` | host giac |
| Steps screen rendered to images | `hostgiac-worktree -V <dir> -e "..."` → `<dir>/<n>_<stop>.ppm` (the real `focus_steps.cc` drawing off screen) | host giac |
| Answer path (`answer.cc`) | `hostgiac-worktree -k -p -e "..."` | host giac |
| Numeric answer check | `tools/hostgiac/numcheck.py <corpus>` | host giac, python3 |
| Calculator app | `tools/dev/build.sh en-steps-v15` (snapshots the tree, builds in WSL) | WSL Ubuntu-22.04, CEdev |
| On-device behaviour | `tools/emu/*.py` (CEmu core, `tools/emu/cases/*.tsv`) | WSL, patched CEmu, **a calculator ROM** |

Upstream's dev scripts expect the author's WSL setup (`wsl.exe -d Ubuntu-22.04`, build tree and ROM paths
under the author's home folders).

### Entry points

- `src/main.cc` app start; `src/console.cc` the console (history, evaluation, keys).
- `console.cc:3589` Enter on an answer → `focus_steps(in, ans)` (`focus_steps.cc:1001`).
- `focus_steps.cc:297` `focus_steps_able()` decides from the **typed text** whether steps are offered
  (the "steps" chip). For `factor(` it calls `alg_able()` (`focus_steps.cc:49`).
- Host: `tools/hostgiac/driver.cc` (`-S` → `print_steps` l.144, `-V` → `view_steps` l.236).

## 2. Expressions: parsing and representation

- No AST of FlowCE's own. Everything is giac's `gen` (`src/giac/gen.h`): `_INT_`, `_ZINT`, `_FRAC`,
  `_IDNT`, `_SYMB` (operator `sommet` + argument `feuille`), `_VECT`.
- Typed text → `answer_prepass()` (`answer.cc`; TI implicit multiplication from `tiinput.cc`:
  `5x` → `5*x`) → `gen g(text, contextptr)` (giac's parser, **not evaluated**).
- `steps.cc` reads `gen`s with small helpers: `is(g,at_x)`, `arg(g)`, `arg(g,i)`, `flat()`,
  `SYM/SYM2`, `ev()` = `eval(g,1,ctx)`.
- Display is the reverse: `gen::print()` → text → `mathinput.cc`/`ui_math.cc` 2D layout → pixels.
  A line that must be shown exactly as written (no reordering, `4*1*6` not `24`) is wrapped in an
  **identifier whose name is the text**: `txt()` (`steps.cc:2551`).

## 3. Factoring today

All of it is in **one file**, `src/steps.cc`, section "factoring (DeltaCE)", lines 2619-2848, about
230 lines. It already implements most of the requested list, **for a polynomial in one variable**.

| Function (`steps.cc`) | Does | Limits |
|---|---|---|
| `factor_steps` 2837 | entry for `factor(...)`: picks the variable, expands, calls `fac_steps` | **returns false when the input has more than one free name**; denominators and non-polynomials refused |
| `fac_steps` 2805 | GCF: content (gcd of numerators / lcm of denominators), sign of the leading coefficient, lowest power of x; then `ffac` on what remains; "prime" messages; **accepts only if it ends where giac's `factor` does** (same number of non-constant factors and the product equals p) | one variable; number coefficients only (`_INT_`, `_ZINT`, `_FRAC`) |
| `ffac` 2768 | recursion driver: by term count picks `two_terms`, `trinomial`, `grouping`, else `rational_root`; replaces the factor in `F_`; recurses on each new factor (depth ≤ 6) | dispatch is by shape in one variable |
| `two_terms` 2659 | difference of squares `a²u²−b²`, sum/difference of cubes, u = x^k | a, b must be numbers (`root_of`) |
| `trinomial` 2690 | perfect square; x²+bx+c by two numbers (`pair_for`); ax²+bx+c by the **ac method finished with grouping**; else irrational roots by the formula; also quadratics in x^k | whole-number coefficients for the pair; one variable |
| `grouping` 2740 | 4 terms, cubic only: `(ax³+bx²)+(cx+d)`, needs `ad = bc` | **degree 3 only, one pairing, no re-ordering**, one variable |
| `rational_root` 2752 | a linear factor found by giac, then the quotient | — |
| `pair_for` 2678 | m·n = AC, m+n = B by trial division | \|AC\| ≤ 8,000,000 (24-bit ints on the calculator) |
| `root_of` 2643 | exact square/cube root of an integer or fraction | numbers only |
| `prodq` 2626, `whole` 2641 | the product as written (`x(x-3)^2`, `-(x-2)(x-3)`), and the "whole so far" line | — |
| `nfactors` 2792 | counts giac's non-constant factors | uses `dep(b)`: depends on the one variable `X` |
| `fac_part` 4097 | factoring as a sub-part of other steps (factor-and-cancel, partial fractions, inequalities) | same engine |
| `eq_factor` 2851 | `solve` of degree ≥ 3: factor, zero product, solve each | same engine |

So against the request:

| Requested | State today |
|---|---|
| 1. GCF, variable GCF, negative leading term | **done for one variable**. Multi-variable GCF (`6x²y+9xy²`): **missing** |
| 2. Grouping, 4 terms, signs, re-ordering | partial: cubic in x with `ad = bc` only. Other degrees (`x⁵+x³+x²+1`), two variables (`xy+2x+3y+6`), trying the other pairings: **missing** |
| 3. x²+bx+c | **done** (`R_FTWO`) |
| 4. ax²+bx+c, AC method + grouping | **done** (`R_FSPLIT`, `R_FGROUP`) |
| 5. Squares, perfect squares, cubes | **done for one variable**; `x²−y²`, `4x²+12xy+9y²`, `8x³+27y³`: **missing** |
| 6. GCF then recurse until fully factored | **done** (`fac_steps` → `ffac`), one variable |
| Prime reported as such | **done** (`R_FPRIME`, `R_FPRIME2`) |

Second gate, in the UI: `alg_able()` (`focus_steps.cc:49-80`) refuses `factor(` text with **more than
one name**, a decimal point, `/` or `^` before a letter, so the steps chip is never offered for
`factor(x^2-y^2)` even if the engine could do it.

Console answer for `factor(...)` is giac's `_factor`, re-ordered by `answer.cc` (`factor_rank` 118,
`factor_before` 363, `keep_factored` 689). Steps must end at that answer.

## 4. Steps: data, generation, rendering

**Data** (`src/steps.h`):

```cpp
struct step_t { unsigned char rule, depth, rel; giac::gen a, b, c, v; };
```

- `rule`: index into the `R_*` enum (`steps.cc:21-44`) and the parallel `RULES[]` table
  (`steps.cc:45-296`), three strings per rule: **title | formula (or 0) | math-line template**. The
  enum and the table must stay in the same order. `rule >= R_ADIST` marks the algebra rules
  (`steps_math` does not merge their numbers).
- `depth`: nesting; a step at a deeper level is "a part" of the one above (the screen shows
  "BACK TO STEP n" when the depth comes back).
- `rel`: an inequality's relation (0 = equation).
- `a,b,c`: the parts that fill the template's `A`, `B`, `C`; `v`: the variable (`V`).
- An empty title means "continues the step above" (`R_ALINE`, `R_ACONT`).

**Generation** (`steps.cc`): `steps_of(input, out, ctx)` (l.4312) dispatches on the outer command
(`at_factor` → `factor_steps`). State is file-static: `out_`, `depth_`, `var_` (`X`), `ctx_` (`CTX`),
`rel_`. A step is appended with `S(rule,a,b[,c])` (l.407); `mark()`/`cut(m)` (l.412) roll back a
failed attempt. Factoring lines are written with `PL(rule, pattern, values...)` (l.2581) →
`line()` (l.2566): `%k` value as giac prints it, `#k` in parentheses unless one term, `$k` as a
power's base, `~` ±. Every factoring rule's template is just `"A"`, and `A` is either such a text
line or a real equation `gen` (`symbolic(at_equal, ...)`).

**Rendering** (`src/focus_steps.cc`): `focus_steps()` → `build()` (l.801: prepass, parse,
`steps_problem` for the heading, `steps_of`, error text "No steps for this one") → `lay_steps()`
(l.544): for each step `steps_title`, `steps_formula`, `steps_table` or `steps_math(...).print()`,
laid out as items (`K_HEAD`, `K_TITLE`, `K_FORM`, `K_EQ`, `K_WORK`, `K_ANS`...) with `add_math()`,
`=` aligned under `=`; `paint()`, `move()` for ▲▼, F4 for another method (`steps_method`). The
answer goes last in a box. `focus_steps_preview()` (l.1077) is the same path drawing off screen for
the host's `-V`.

There is **no per-rule rendering code**: a new factoring step that uses an existing or new `R_F*`
rule with template `"A"` renders with zero changes to `focus_steps.cc`.

## 5. Existing utilities that overlap with the feature list

See `docs/REUSE_LEDGER.md` for the file:line table. In short: giac supplies `gcd`, `lcm`, `_factor`,
`_quo`, `_coeff`, `expand`, `normal`, `ratnormal`, `subst`, `lidnt`, `_numer`, `_denom`, `_degree`,
`_lcoeff`, `_content`/`_primpart` (multivariate), `abs`; `steps.cc` supplies the step writer, the
line formatter, product/sum flattening, exact roots, the factor-pair search, the product printer
and the "ends where giac does" check. Term order and sign display come from giac's printer plus
`answer.cc`'s ordering. There is no LaTeX/MathJax/KaTeX anywhere.

## 6. Tests and where they live

| Kind | Where | Convention |
|---|---|---|
| Host unit tests (editor, input pre-pass) | `tests/host/*.cc`, `run_*_tests.sh` | hand-rolled `PASS`/`FAIL` lines + summary, exit non-zero on failure, `-Werror`, builds into a temp dir |
| Steps, as text | `tools/hostgiac/stepsrun.sh` over corpora (`corpus_*.txt`, one problem per line, `#` comments) | `== problem [ok, N steps, ms]` then one line per step; summary counts "with steps". **No expected-output files are checked in**: the author compares by eye / by count |
| Answers | `tools/hostgiac/numcheck.py` (`kind ; expr ; ...` corpora) | numeric check independent of how giac found the answer |
| Leaks/crashes | `tools/hostgiac/corpus.sh` (ASan/LSan) | Linux only |
| Problem generators | `tools/hostgiac/gen_problems.py` (seeded, textbook families) | calculus only |
| On-device | `tools/emu/cases/*.tsv` (`name<TAB>input or keys`), `batch.py` compares the emulator with the host | needs a ROM |
| Installer page | `tools/site-test/*` | unrelated |

Factoring coverage today: 4 lines in `exprs_cases.txt` (`x^2-1`, `x^2-5x+6`, `x^3-x`, `x^4-1`) and a
handful of emulator cases. **There is no factoring test suite and no golden output.**

## 7. Dead, legacy, TODO

- `.github/workflows/build.yaml`: KhiCAS's CI, manual only, wrong bundle names for FlowCE.
- `mkappen`, `mkappfr`, `mkappl2`, `bundle`, `transfert_tilp.sh`: KhiCAS's build wrappers; FlowCE
  releases use `tools/dev`.
- Non-steps variants (`KHICAS=1`, `UNITS=1`, `TILOOK=1`, French `menufr.cc`) do not compile
  `steps.cc` (`#if defined FLOWCE_STEPS || defined HOSTGIAC`): not affected by this work.
- `FIXME`s: `console.cc:3250`, `console.cc:4280`, `main.cc:1601/1733/1771` (turtle, session save):
  KhiCAS leftovers, unrelated.
- "(DeltaCE)" in comments is the project's earlier name for the steps build, not a dead path.
- `tools/hostgiac/fix.patch`, `extra.patch`, `mk*patch.sh`, `setup_*work.sh`: leak-fix archaeology
  against old giac commits; `build.sh worktree` does not use them.
- No deprecated-API markers in `src/`. giac calls used by the factoring code (`_factor`, `_coeff`,
  `_quo`, `gcd`, `lcm`, `expand`, `ratnormal`, `normal`, `subst`, `lidnt`) all exist in the pinned
  submodule.

## 8. Baseline on this machine (2026-11-12)

See `.orch/LOG.md` for the exact output. This PC has no WSL, no CEdev and no ROM, so:

- Host unit tests and host giac: built with MSYS2 gcc (no ASan there).
- Calculator app build and emulator runs: **not possible here yet** (open issue in the log).
