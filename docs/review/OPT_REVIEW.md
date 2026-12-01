# Review of 2012be8..HEAD (size-steps): INCOMPLETE (usage limit reached)

**Verdict: no behaviour change found so far. The review is not finished, so I did not touch review.ok.**

## Findings
None confirmed. Risks and open items:
1. `sub()` now takes `const gen&`. Three sites passed `vecteur` arguments, which used to call giac's vecteur overload of `subst`: `fill` (steps.cc:965), `lin` (4341), `pf_steps` (4456). They now go through the gen overload, which forwards to the same vecteur overload when both arguments are `_VECT` and the sizes match. I read ksubst.cc:557-600 and sortsubst. Sizes are equal at all three sites. For numeric `e` it returns `e` early where the old path rebuilt an equal value. I judge it equivalent, but it is the one overload change in the diff.
2. `tr_basic` (steps.cc:3749) has a local `bool zero` that shadows giac's `zero`. Changed lines there only use `zero` before line 3749, and the author kept `gen(0)` after it. Fine.
3. Local variables named `ab` exist (lines 1561, 2285, 2464, 3952). No call to the `ab()` helper sits in those scopes.
4. KW (whole-file answer run) output differs in length: old 1472 lines, new 1348. In the old run the process aborted on a giac `uvector.h` assertion (also seen on `propfrac(5)`, `propfrac((x^2+1)/(x^2+1))` and `sum(sin(n*pi)/n,n,1,inf)` in both binaries); the new run's output stops 124 lines earlier. I did not look into why, and it may only be output flushing at the abort. Unresolved.
5. Calculator only, not judgeable on a PC: extra NOINL call frames (stack depth), argument evaluation order under clang (left to right) against gcc on the host, flash and RAM layout of `RULES`/`TPLS`, and on-device timing.

## Verified mechanically
- `RULES`/`TPLS`: I compiled old and new tables and expanded them to title|formula|template. All 243 rows are identical. The row count equals `R_NRULES` (static_assert compiled). No sizeof(RULES) use remains.
- Helpers: `.orch/rv/rev.pl` rewrites every helper call in each added line back to the expression it replaced and compares with the removed line. Result: 462 line pairs equal, 151 are table or accessor lines (checked above), 0 differ, 0 precedence flags. The unpaired hunks are only definitions, and I read each body.
- Types: a template/static_assert build (`steps_chk.cc`) found no non-`gen` argument to any helper beyond the three `vecteur` `sub` sites (item 1), the `int` literals in `evm(2,e)`/`evm(4,pi)`, and one `double` already present in the old code (line 697).
- Constants: callees receiving `zero/plus_one/plus_two/minus_one` are `S`, `SYM`, `SYM2`, `symb_pow`, `evq`, `ratq`, `Ls`, `PL`, `el_norm`, `eq_trig`, `test_pt`, `sub`, `symb_equal`, `ev`. None has an int overload (`symb_pow` has gen,gen only; `gen*int` and `int*gen` convert to gen). There are no static initializers using them. No `#if` line changed and no changed line lies in a TICE or HOSTGIAC conditional.
- `focus_steps.cc`: `refused()` bit by bit. The `solve` caller gets 16 entries (NA). The `factor` caller gets those 16 plus `sqrt(` and `/(` (NA|NF). `one_name` gets 10 (N1). `ineq_able` gets 15 (NI). All match the old lists. `names()` equals the old loops. The early return becomes `v=0`, and the final `return v!=0` gives the same result.
- Brief checks: golden 11 passed / 0 failed. The factor tests and `run_able_tests.sh` were started, but I did not read their results. `run_golden.sh` passed, which includes `steps_calc` (5,440 lines) and `steps_misc` (534 lines) identical.

## Differential test (run A)
1,510 new inputs (`.orch/rv/corpus/c1..c9`) covering derivatives, integrals, limits, sums, series, equations of every kind, inequalities, systems, abs, division, partial fractions, completing the square, implicit differentiation, applications, factoring and odd cases. 1,251 produced steps. They reach 44 of the 55 rule titles that no golden covers. Modes S1 (one process per input, `-S`), K1 (`-k -p`), SW (one process per 150 inputs, `-S`) all complete. Results: S1 differs on 4 lines, K1 on 4, SW on 2. Every one is the source path inside the same giac assertion message from the same pre-existing abort; all other output is identical. KW is item 4. The `-Q` gate run on the new binary did not finish, so there is no gate diff yet (the old output exists).
- Not run: corpus `c10_rare.txt` (`.orch/rv/corpus2`), and the division methods with `STEPS_METHOD=1/2` (synthetic division, cancel).
- Rules still unreached: Fundamental theorem of calculus, An excluded value: not a solution, Complete the square in, Put it back, the four synthetic-division rules (they need `STEPS_METHOD=1`), Quotient rule of logs, Move the logs to one side. Their changed lines are only the mechanical helper and constant replacements above. Each has been read twice.

## To finish
Run `run_diff.sh` on `corpus2/c10_rare.txt` with `STEPS_METHOD=0,1,2`, the `-Q` gate on the whole corpus, and look at item 4. The `review-base` worktree is removed. Scripts and outputs are in `.orch/rv/`.

---
# Update (review resumed after the usage limit)

**Final verdict: no behaviour change found.**

- Item 4 above (the KW length difference) was an artifact: I had read `A.KW.new.txt` while the run was still writing. With run A finished, KW (1472 lines each) and the `-Q` gate run are identical for old and new, 0 differing lines.
- Run A, final: 1,510 inputs. The gate run and the answer-mode runs (K1, KW) show no real differences. In the steps modes (S1, SW) the only differing lines are the source path inside the same giac `uvector.h` assertion message, from a crash that occurs identically in both binaries. The gate (`-Q`) output is identical on all 1,510.
- Run B: `corpus2/c10_rare.txt` (107 inputs: Fundamental theorem, excluded values, log rules, completing the square inside integrals, divisions) with `STEPS_METHOD` 0, 1 and 2, all five modes: 0 differing lines in every combination.
- Run D1: the 437 division, partial-fraction, completing-the-square and odd inputs (`corpus2/div.txt`) with `STEPS_METHOD=1` (synthetic division; the "Write c" and "Bring down" rules appear in the output): S1, K1, SW, KW and Q differ only in the assertion-message path, nothing else.
- Total differential: about 2,050 distinct inputs, many run in several modes.
- Not completed: `STEPS_METHOD=2` over `div.txt` (D2; method 2 was covered on `c10_rare.txt` only) and a per-chunk answer-mode comparison; both were still running when I stopped. Not judgeable on a PC: calculator stack depth, clang argument evaluation order, on-device timing.
