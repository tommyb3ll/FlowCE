# Optimization plan

Read `docs/OPT_MAP.md` and `docs/BASELINE_METRICS.md` first. Nothing here has been done.

## 0. What the measurements decide

1. **Only flash size can be measured precisely here** (to the byte, 40 s per build). Memory and
   calculator speed cannot be measured at all; PC speed shows no hot path. By the brief's own rule
   ("drop anything unmeasured"), every task below is a **size** task, with duplication removal as
   the usual means. No memory task and no speed task is proposed.
2. **Only host-testable files may be touched.** A change in a file whose behaviour cannot be pinned
   on this PC (the console, the menus, the graph screen, statistics, the catalog, the editor, the
   allocator) cannot be proven behaviour-preserving, so those files are out, however large.
   In: `steps.cc`, `answer.cc`, `analyze.cc`, `focus_steps.cc`.
3. **The goal has a number**: at least **6,304 B** back (what the factoring expansion added), so
   that the app is no larger than upstream's. Stretch: 19,114 B (under the limit in this build).

## 1. Ranked candidates

Gains are estimates, to be replaced by measured bytes. An item that does not measure is dropped by
its worker and listed in the report.

| # | What | Where | Evidence | Expected | Risk | Proof of same behaviour |
|---|---|---|---|---|---|---|
| 1 | Factoring section: one writer for the `q = (a)*(b)` lines, one sign test, `fvars` computed once per factor, the two-numbers and ac lines of `trinomial` written once | `steps.cc` factoring section (`trinomial` 5,355 B, section 20,292 B) | section grew 230 to 347 lines, +6,304 B in the app | 2-4 KB | low | factoring goldens (16), checker on 12 corpora, 4 seeds |
| 2 | Shared helpers for repeated call sequences (`ev(expand(x))`, `is_zero(normal(a-b))`, `symbolic(at_equal,makesequence(a,b))`, sign-of-print test) | `steps.cc`, whole file (40 + 16 + 13 + 6 sites) | counts in OPT_MAP section 5; the file's own note that per-site code once cost 25 KB | 2-5 KB | low | all steps goldens (calculus 732, misc 68, factoring), render hashes |
| 3 | `RULES[]`: the template column is `"A"` 117 times and `"A=B"` 74 times; store a 1-byte template index instead of a 3-byte pointer per rule | `steps.cc:45-300`, `steps_math`, `tpl_of` | 300 rules x 3 pointers; identical strings are merged by the linker, the pointers are not | 0.5-1 KB | low to medium (touches every rule's lookup) | all steps goldens, render hashes |
| 4 | Largest step functions: common sequences factored inside `ssteps` (11.3 KB), `positive_first` (13.2 KB), `app_` (8.6 KB), `lsteps` (5.2 KB) | `steps.cc:1973, 3992, 2365, 1710` | symbol sizes | 1-4 KB | medium (dense code) | steps goldens; `app_` needs new goldens first (applications are not in the safety net: the worker adds them from the unmodified code before touching it) |
| 5 | `answer.cc`: repeated normalization and print sequences; `known_sum` (9.4 KB), `answer_after` (5.7 KB) | `answer.cc:1705, 4022` | symbol sizes; 78.8 KB file | 1-3 KB | medium (answers are the product) | answers goldens (1,500 inputs), forms golden |
| 6 | `analyze.cc`: `analyze_of` is one 16.4 KB function with repeated report-line building | `analyze.cc` | symbol size | 1-2 KB | medium | analysis golden (28 functions) |
| 7 | `focus_steps.cc`: one scan shared by `alg_able` and `one_name`, one `no[]` list | `focus_steps.cc:49-96, 230` | duplicated loops and lists (OPT_MAP section 5) | 0.2-0.5 KB | low | gate table (154), render hashes |

Dropped, and why:

- Anything in `console.cc`, `focus.cc`, `focus_menu.cc`, `focus_graph.cc`, `focus_stats.cc`,
  `focus_catalog.cc`, `menufr.cc`, `file.cc`, `main.cc`, `allocator_custom.c`: behaviour not
  pinnable here.
- Fonts (`ui_fontdata.c`, 67 KB): data; a different encoding is a rendering risk and only the
  steps page is pinned.
- Compiler and linker flag changes: the upstream makefile documents that each was traded against
  calculator speed measured on the emulator; that cannot be re-measured here.
- Caching, memoization, algorithm changes for speed: no measured hot path.
- Memory work: no measurement.
- `mathinput.cc`: its unit test is broken at baseline; coverage too thin.
- Dead-code removal: no proven-dead code found.

## 2. Tasks (exclusive ownership)

`steps.cc` is one file, so items 1-4 are one worker's queue, in that order (one optimization per
commit, measured and verified after each).

| Task | Items | Owns | Parallel with |
|---|---|---|---|
| `size-steps` | 1, 2, 3, 4 | `src/steps.cc`; new goldens for applications under `tests/host/opt/` | all others |
| `size-answer` | 5 | `src/answer.cc` | all others |
| `size-analyze` | 6 | `src/analyze.cc` | all others |
| `dedupe-focus-steps` | 7 | `src/focus_steps.cc` | all others |

Each commit: clean app build with `cebuild.sh` in the worker's LF clone (bytes before and after in
the commit message), host build, `opt/run_golden.sh`, `run_factor_tests.sh`, unit tests. Any golden
difference: revert the commit. A commit that saves under 100 B and adds complexity is not kept. No
change to public headers, outputs, messages or file formats. Because all four tasks end in one LTO
link, the orchestrator re-measures after each merge (savings do not simply add).

## 3. Final verification (after merges)

All goldens and suites identical; app size table before and after; a fresh reviewer with no context
audits the whole diff against OPT_MAP's inventory.

## 4. Risks to accept or decline

- The other build variants (KhiCAS + Flow, units, TI look, French) are not built or tested here.
  `steps.cc` and `focus_steps.cc` are compiled only in the steps build; `analyze.cc` is also in
  the KhiCAS + Flow build (the graph's key points), and
  **`answer.cc` is in every variant**. Declining `size-answer` and `size-analyze` removes that risk.
- Nothing is tested on a calculator or emulator. The goldens prove the same output on a PC build of
  the same sources; a compiler difference on the eZ80 would not show.
