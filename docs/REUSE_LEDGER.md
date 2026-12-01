# Reuse ledger

Rule: **only rows marked Missing may be written from scratch.** "Extend" means change the existing
function in place (and delete what the change replaces); never add a second function that does the
same job. If you think something is missing and it is not in this table, stop and ask
(`.orch/questions/<task>.md`).

All `steps.cc` / `focus_steps.cc` lines are at upstream `68cddf6`. giac headers are under `src/giac/`.

## Step output and display

| Need | Existing | Verdict |
|---|---|---|
| Step record | `struct step_t` `src/steps.h:10` | Reuse as-is. No new fields |
| Append a step | `S(rule,a,b[,c])` `steps.cc:407,411` | Reuse as-is |
| Roll back a failed attempt | `mark()`, `cut(m)` `steps.cc:412-413` | Reuse as-is |
| A line shown exactly as written | `PL(rule,pattern,...)` `steps.cc:2581`, `line()` `2566` (`%k`, `#k`, `$k`, `~`), `txt()` `2551` | Reuse as-is. Up to 6 values per line |
| Print / parenthesize a value | `pr()` `2552`, `par()` `2553`, `base()` `2558` | Reuse as-is |
| Continuation line ("= ...") | rule `R_ALINE` (empty title) | Reuse as-is |
| "The whole so far" line | `whole()` `2641`, `prodq()` `2626` (merges repeated factors, carries the sign) | Reuse as-is |
| Rule titles / formulas | `R_F*` enum `steps.cc:32`, `RULES[]` `163-177` | Reuse the 15 existing rules. A new title only for a step no rule names: see "Missing" |
| Title, formula, math line of a step | `steps_title`, `steps_formula`, `steps_math` `steps.cc:303,311,362` | Reuse as-is |
| The steps screen (layout, numbering, parts, answer box, ▲▼, F4) | `focus_steps.cc`: `build` 801, `lay_steps` 544, `paint`, `move`, `focus_steps` 1001 | Reuse as-is. **No new display code** |
| Problem heading | `steps_problem` `steps.cc:2454` (the `at_factor` branch at 2466) | Reuse as-is |
| "Does not factor" messages | `R_FPRIME` (no real roots), `R_FPRIME2` (does not factor further), emitted in `fac_steps` `2811,2830` | Reuse; Extend the test to several variables |
| Off-screen render for tests | `focus_steps_preview` `focus_steps.cc:1077`, driver `-V` `tools/hostgiac/driver.cc:236` | Reuse as-is |
| Steps as text for tests | driver `-S` `tools/hostgiac/driver.cc:144`, `tools/hostgiac/stepsrun.sh` | Reuse as-is |
| Steps offered for a typed line | `focus_steps_able` `focus_steps.cc:297`, `alg_able` `49` | **Extend** `alg_able`: `factor(` may have more than one name |

## Polynomial and number helpers

| Need | Existing | Verdict |
|---|---|---|
| Integer / polynomial gcd, lcm | giac `gcd(a,b)`, `lcm(a,b)` `gen.h:1079-1081` (work on multivariate polynomials too) | Reuse as-is |
| Coefficients in the main variable | `coeffs(q)` `steps.cc:2642` (giac `_coeff`, `misc.h`) | Reuse as-is (coefficients may then be polynomials in the other names) |
| Coefficient of x^k, degree ≤ 2 | `co(p,k)` `steps.cc:2488` | Reuse as-is |
| Numeric content with sign of the leading term | inside `fac_steps` `steps.cc:2812-2823` | **Extend** to a monomial GCF over every variable |
| LCD of fractions | `lcd(a,b,c,d)` `steps.cc:2493` | Reuse as-is |
| x^k | `up(k)` `steps.cc:2657` | Reuse as-is |
| Exact square / cube root of a number | `root_of(c,k,r)` `steps.cc:2643` | **Extend** to a monomial (`9y²` → `3y`, `27y³` → `3y`) |
| Two numbers with product AC and sum B | `pair_for` `steps.cc:2678` (bounded for 24-bit ints) | Reuse as-is |
| Difference of squares, sum/difference of cubes | `two_terms` `steps.cc:2659` | **Extend** (b a monomial) |
| Perfect square, x²+bx+c, ac method, irrational roots | `trinomial` `steps.cc:2690` | **Extend** (x²+bxy+cy² and ax²+bxy+cy²: C a monomial square/multiple) |
| Grouping of 4 terms | `grouping` `steps.cc:2740` | **Extend**: any 4 terms (other degrees, two variables), the three pairings, a "rearranged" line when the first pairing fails |
| A rational root and its quotient | `rational_root` `steps.cc:2752` | Reuse as-is |
| Strategy dispatch and recursion | `ffac` `steps.cc:2768` | **Extend** the dispatch conditions only |
| GCF first, then the rest, then the check | `fac_steps` `steps.cc:2805` | **Extend** |
| Entry, variable choice | `factor_steps` `steps.cc:2837` | **Extend**: several names; pick the main variable |
| "Ends where giac's factor does" check | `nfactors` `steps.cc:2792` + `fac_steps` `2832-2835` | **Extend**: `dep(b)` tests one variable only |
| Factoring as a part of other steps | `fac_part` `steps.cc:4097`, `eq_factor` `2851` | Reuse as-is (must keep working: regression) |
| Flatten a product / sum | `flat(at_prod|at_plus,g,v)` `steps.cc:474` | Reuse as-is |
| Is it a polynomial | `polyf` `steps.cc:486` | Reuse as-is (already multi-name) |
| Depends on a variable | `dep(g)`, `dep(g,x)` `steps.cc:441-444` | Reuse as-is |
| Free names of an expression | giac `lidnt` `prog.h:226` (used at `steps.cc:2839`) | Reuse as-is |
| Expand, normalize, compare | giac `expand` `lin.h:60`, `normal`, `ratnormal` `sym2poly.h:48-51`; `ev()` `steps.cc:414`; `written()` `2498` | Reuse as-is |
| Polynomial division | giac `_quo`, `_rem` `usual.h` | Reuse as-is |
| The reference answer | giac `_factor` `sym2poly.h` | Reuse as-is. Never hand-roll a factorizer: the steps explain giac's answer |
| Degree, leading coefficient, content | giac `_degree`, `_lcoeff`, `_content`, `_primpart`, `_valuation`, `_total_degree` `misc.h` | Reuse as-is where needed |
| Sign tests | giac `is_positive`, `is_strictly_positive`, `is_zero`, `is_one`, `is_minus_one`, `abs` | Reuse as-is |
| Term order, sign display, implicit multiplication | giac's printer + `answer.cc` (`factor_rank` 118, `factor_before` 363, `keep_factored` 689); input pre-pass `answer_prepass` | Reuse as-is. Do not sort terms by hand |
| Loop / symbol helpers | `EACH`, `EACHW` `steps.cc:454-455`, `SYM`, `SYM2`, `is`, `arg` `446-452` | Reuse as-is |
| Interrupt / budget | `ctrl_c`, `interrupted` checks as in `ffac` `2772` | Reuse as-is |

## Tests

| Need | Existing | Verdict |
|---|---|---|
| Host binary | `tools/hostgiac/build.sh worktree`, `Makefile` | Reuse. **Extend** minimally so it builds without ASan on MSYS2 (see PLAN, task `host-env`) |
| Run a corpus of problems through the steps | `tools/hostgiac/stepsrun.sh` | Reuse as-is |
| Corpus format | one problem per line, `#` comments (`tools/hostgiac/corpus_*.txt`) | Reuse the format |
| Seeded problem generator | `tools/hostgiac/gen_problems.py` (calculus families) | Reuse its conventions (seed, `--kind`, `--n`); factoring families are **Missing** |
| Independent check of answers | `tools/hostgiac/numcheck.py` (numeric, calculus kinds) | Reuse its conventions; a factoring step checker is **Missing** |
| Expected-output (golden) files for steps | none | **Missing** |
| Emulator cases | `tools/emu/cases/*.tsv` | Reuse the format (cannot run here: no ROM) |

## Missing (may be written new)

1. **Multi-variable GCF** logic (monomial content over all names) — new code inside `fac_steps`.
2. **Monomial roots** for the special patterns — new branch inside `root_of` or one small helper
   next to it.
3. **General 4-term grouping** (pairings, re-ordering) — rewrite of `grouping`'s body; one new rule
   title if a "Rearrange the terms" line is shown (`R_FREORD`, appended at the end of the factoring
   block of the enum **and** of `RULES[]`).
4. **Main-variable choice** for several names — a few lines in `factor_steps`.
5. **Factoring step checker** (`tools/hostgiac/factorcheck.py`): parses `-S` output, checks that
   every equation line is an identity and that the last product equals the input and the answer.
6. **Factoring problem generator** (`tools/hostgiac/gen_factor.py`) and its corpora.
7. **Golden files** and the runner `tests/host/run_factor_tests.sh`.
8. README section for the new capabilities.

Nothing else is missing. In particular: no new step struct, no new renderer, no new line formatter,
no new gcd, no new factor-pair search, no hand-written polynomial arithmetic.
