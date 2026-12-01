# Optimization map

Branch `optimize`, cut from `factoring-expansion` at `5d8b8ca` (upstream `68cddf6` + the factoring
expansion). Safety-net commit: `a83565d`. The general map of the codebase (stack, data model, steps
engine, tests) is `docs/CODEBASE_MAP.md`; this file adds what optimization needs. Priorities given
by the user, in order: **flash size, memory, duplication/readability, runtime speed**. Off-limits:
vendored code (`src/giac/**`, `src/tommath/**`, `ustl/**`, `src/ustl/**`).

## 1. Stack and commands (this PC)

| What | Command |
|---|---|
| Calculator app, release configuration (STEPS=1, CE toolchain v15.0, clang 19.1.0) | a local script (not in the repo) that prints `_DEMO.bin=<bytes>` (40 s clean) and reproduces `tools/dev/wsl_build_v15.sh` (variant `en-steps-v15`) |
| Host binary | MSYS2: `SAN= bash tools/hostgiac/build.sh worktree` |
| Behaviour goldens | `bash tests/host/opt/run_golden.sh <host binary>` (10 sets, 8320 lines) |
| Factoring goldens + step checker | `bash tests/host/run_factor_tests.sh <host binary>` (31 checks) |
| Unit tests | `tests/host/run_mathedit_tests.sh`, `run_tiinput_tests.sh`, `factor_able/run_able_tests.sh` |
| Lint | none in the project |

Pinned: giac submodule `054c86b`; CE toolchain v15.0 (upstream also builds v14.2 and a nightly);
MSYS2 gcc 16.2.0 for the host. No package manager, no third-party runtime dependencies besides the
vendored giac, tommath and uSTL.

Toolchain traps found while setting this up (they matter for measuring):
- The makefile detects v15 with `$(shell ...)`; under the Windows toolchain's `cmd.exe` shell that
  comes back empty and the build **silently uses the v14 flags** (app 3,154,215 B instead of
  2,830,855 B). `cebuild.sh` passes the v15 flags explicitly. Always check the size is in the
  2.83 MB range.
- Builds must come from an LF checkout (a separate clone with `core.autocrlf=false`).

## 2. Architecture and module boundaries

```
keys → console.cc (line editor, history) ── focus*.cc (the Focus UI: stage, menus, catalog, graph,
        │                                    stats, editor, steps page)       ui_gfx.c ui_font.c ui_math.cc
        │  text                                                               mathinput.cc mathedit.cc
        ▼
     answer.cc: prepass (tiinput.cc) → giac parse → before-eval rewrites → giac eval → after-eval
        │        normalization → textbook text; F4 forms
        ▼
     giac (src/giac, vendored)        steps.cc: explains an answer as step_t records
                                      analyze.cc: analyze(f) report
```

Own code is about 34,000 lines in `src/*.cc|c|h`; giac is the bulk of the binary.

## 3. Where the bytes are

Packed app (`_DEMO.bin`): **2,837,159 B**. Limit 2,818,045 B (43 flash pages). Symbol sizes from
the linked ELF, attributed to source files by function name (approximate: static names shared by
several files are not attributed):

| Own file | Bytes | Host-testable? |
|---|---|---|
| `steps.cc` | 204,226 | yes (steps goldens, factoring suite) |
| `answer.cc` | 78,829 | yes (answers, forms goldens) |
| `ui_fontdata.c` | 67,041 | data (fonts); rendered through goldens only for the steps page |
| `focus_graph.cc` | 58,763 | **no** |
| `console.cc` | 38,374+ | **no** |
| `focus_menu.cc` | 30,600 | **no** |
| `analyze.cc` | 29,544 | yes (analysis golden) |
| `focus_stats.cc` | 28,120 | **no** |
| `mathinput.cc` | 26,060 | partly (its unit test does not build with gcc 16; render hashes cover layout) |
| `focus.cc` | 17,471 | **no** |
| `menufr.cc` | 15,183 | **no** |
| `ui_gfx.c` | 14,994 | partly (render hashes) |
| `focus_steps.cc` | 10,974 | yes (render hashes, gate table) |
| `main.cc`, `focus_catalog.cc`, `file.cc`, `ui_math.cc`, `k_csdk.c`, `tiinput.cc`, `mathedit.cc`, others | < 11,000 each | mixed |
| vendored (giac, uSTL, tommath) | ≈ 1.85 MB+ | off-limits |

Largest own functions: `analyze_of` 16,451; `Console_GetKey` 15,691; `run` 14,922;
`positive_first` (steps.cc:3992) 13,199; `ssteps` (steps.cc:1973) 11,303; `paint` 10,416;
`known_sum` (answer.cc:1705) 9,373; `app_` (steps.cc:2365) 8,567; `doMenu` 7,179; `cons` 7,101;
`answer_after` (answer.cc:4022) 5,709; `trinomial` (steps.cc, factoring) 5,355; `lsteps` 5,234.
The factoring functions together: 20,292 B. `RULES[]` strings in steps.cc: about 8.9 KB.

## 4. Feature inventory

Every feature, the code that implements it, and whether its behaviour can be pinned on this PC.
"Pinned" means a golden or test would fail if its output changed.

| Feature (user-facing) | Code | Pinned by |
|---|---|---|
| Typed line → answer in textbook form (exact + decimal) | `answer.cc` (`answer_prepass`, `answer_before`, `answer_after`, text forms), `tiinput.cc`, `tiinput_glue.cc`, giac | `opt/golden/answers_*.txt` (1,500 inputs), tiinput tests (266) |
| F4: other forms of an answer | `answer.cc` (`form_compute`) | `opt/golden/forms.txt` |
| Steps for derivatives, integrals, limits, sums, series | `steps.cc` | `opt/golden/steps_calc.txt` (732 problems) |
| Steps for equations, inequalities, systems, abs, exp/log/trig equations, division, partial fractions, completing the square, implicit differentiation | `steps.cc` | `opt/golden/steps_misc.txt` (68 problems) |
| Steps for factoring | `steps.cc` factoring section | factoring goldens (16 files), checker, 12 corpora |
| Steps offered for a typed line | `focus_steps.cc` `focus_steps_able` | gate table (154 lines) |
| The steps page (layout, numbering, parts, answer box) | `focus_steps.cc`, `ui_math.cc`, `mathinput.cc`, `ui_gfx.c`, `ui_font.c`, `ui_fontdata.c` | `opt/golden/render.txt` (28 problems, 163 image hashes), factoring render script |
| `analyze(f)` report | `analyze.cc`, drawn by `focus_steps.cc` (`lay_report`) | `opt/golden/analysis.txt` (28 functions); **its drawing is not pinned** |
| 2D input editing (boxes, caret, delete) | `mathinput.cc`, `mathedit.cc`, `mathinput_glue.cc` | mathedit tests (227 + fuzz); mathinput test **broken at baseline** |
| Console: history, keys, evaluation loop, sessions | `console.cc`, `main.cc`, `file.cc` | **not pinned** (calculator only) |
| Focus stage, start screen, themes (nine) | `focus.cc`, `ui_gfx.c` | **not pinned** |
| Menus (F1-F5, math, mode, more), What next? | `focus_menu.cc` | **not pinned** |
| Command search (catalog) | `focus_catalog.cc`, `menufr.cc`, `catalog_text.h` (generated by `tools/catpack.py`) | **not pinned** |
| Graph screen (functions, equations, parametric, polar, slope fields, trace, table, key points, tangent/normal, areas) | `focus_graph.cc` | **not pinned** |
| Statistics and probability | `focus_stats.cc`, `prob_math.h` | `tools/prob/prob_test.cc` exists (not run here); screens **not pinned** |
| Calculus applications (area, volumes, arc length, surface, average) | `steps.cc` (`app_`), forms in `focus_menu.cc` | steps side partly (none in the goldens yet: **gap**) |
| Program editor (KhiCAS + Flow build) | `focus_edit.cc`, `textGUI.cc` | not built in the steps variant; not pinned |
| Memory handling (custom allocator, out-of-memory recovery) | `allocator_custom.c`, `main.cc` | **not pinned** |
| Installer page, bundles | `site/`, `app_tools/` | `tools/site-test` (not run) |
| Other build variants: KhiCAS + Flow (`KHICAS=1`), units, TI look, French | same files under `#ifdef` | **not built or pinned here** |

Public interfaces that must not change: the functions declared in `steps.h`, `answer.h`,
`analyze.h`, `focus.h`, `mathinput.h`, `mathedit.h`, `tiinput.h`, `ui_*.h`; the host driver's
options; the `step_t` layout; the session file format (`file.cc`); the catalog text format.

## 5. Findings

Measured or directly observed:

- **Size is over budget in this build**: 2,837,159 B against 2,818,045 B. Upstream's own commit
  built the same way is 2,830,855 B, also over, while upstream's release fits: this PC's toolchain
  build runs at least 12.8 KB larger than the author's. The factoring expansion added **6,304 B**.
  Whether the author's build still fits after +6.3 KB is unknown, so getting those bytes back is
  the first goal.
- `steps.cc` is the largest own file by far and is fully host-testable.
- Repeated patterns in `steps.cc` (counted): 46 `PL(` call sites each with its own format string;
  40 `ev(expand(`; 13 `symbolic(at_equal,makesequence(`; 16 `is_zero(normal(`/`is_zero(ratnormal(`;
  6 `pr(x)[0]=='-'` sign tests; `fvars()` re-run on the same value in `ffac`, `others`,
  `nfactors`. Each call site costs call-sequence bytes on the eZ80; a shared helper usually costs
  less (the file's own header says so: "One function for every line: each built with strings at
  its place made the factoring 25 KB").
- Duplicated logic: `alg_able` and `one_name` in `focus_steps.cc` (lines 60-69 and 86-96) contain
  the same "one name besides the calls" scan; three near-identical `no[]` string lists (lines 55,
  83, 230).
- Host run time is dominated by process start: the 732 calculus problems spend 2.8 s in `steps_of`
  in total (3.8 ms each). There is **no measured hot path on the PC**, and on-calculator time
  cannot be measured here.
- Dead-code candidates were not confirmed for any file: none is proposed.

Not measurable on this PC (no optimization may be justified by these):

- Calculator run time and heap use (needs CEmu with a calculator ROM).
- Host heap peaks (`STEPS_PEAK` needs AddressSanitizer; MSYS2 gcc has none).
- Anything about the screens that are "not pinned" above.
