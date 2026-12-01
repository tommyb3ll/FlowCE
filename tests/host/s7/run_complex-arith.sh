#!/bin/bash
# Host tests of the steps for arithmetic with i (src/steps.cc "arithmetic with i", through the host giac binary).
# Usage: bash tests/host/s7/run_complex-arith.sh <binary> [--regen]
#   <binary>  the host giac driver (tools/hostgiac/build.sh worktree: $HG_BUILD/bin/hostgiac-worktree)
#   --regen   rewrite golden_complex-arith.txt from the binary's current output. Only on purpose: it locks behaviour.
# What it runs, each PASS/FAIL, a summary last, exit status 1 on any failure:
#   1. corpus_complex-arith.txt: the `-S` output of every problem (times stripped) against golden_complex-arith.txt
#   2. tools/hostgiac/cxcheck.py on the corpus: every line of every chain evaluated by giac's plain evaluator,
#      equal to the console value; the last line equal to the console answer; refused inputs have no steps
#   3. the checker's self-test (selftest_complex-arith/: wrong outputs it must flag, right ones it must pass)
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
bin=; regen=0
for a in "$@"; do
  case $a in
    --regen) regen=1 ;;
    *) bin=$a ;;
  esac
done
[ -n "$bin" ] || { sed -n '2,3p' "$0"; exit 2; }
[ -x "$bin" ] || { echo "no such binary: $bin"; exit 2; }
bin=$(cd "$(dirname "$bin")" && pwd)/$(basename "$bin")
py=${PYTHON:-}
if [ -z "$py" ]; then
  for c in python3 python; do
    if command -v "$c" >/dev/null 2>&1 && "$c" -c 'import sys; sys.exit(sys.version_info<(3,6))' >/dev/null 2>&1; then py=$c; break; fi
  done
fi
[ -n "$py" ] || { echo "no Python 3 found (set PYTHON)"; exit 2; }
W(){ if command -v cygpath >/dev/null 2>&1; then cygpath -m "$1"; else printf '%s\n' "$1"; fi; }
export ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=0}
corpus=$here/corpus_complex-arith.txt
golden=$here/golden_complex-arith.txt
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT
# the outputs, in order, one process per problem (a trailing "# expect: ..." tag is not part of the problem)
out=$T/out.txt; : > "$out"
grep -v -E '^(#|[[:space:]]*$)' "$corpus" | tr -d '\r' | sed -E 's/[[:space:]]+#[[:space:]]*expect:.*$//' | while IFS= read -r p; do
  timeout 60 "$bin" -S -e "$p" 2>&1 | sed -E 's/, [0-9.]+ ms\]$/]/' >> "$out" || echo "== $p   [TIMEOUT or crash]" >> "$out"
done
if [ $regen = 1 ]; then
  { echo "# golden: the exact -S output of the engine for corpus_complex-arith.txt, times stripped."
    echo "# Written by: bash tests/host/s7/run_complex-arith.sh <binary> --regen. Only on purpose."
    cat "$out"; } > "$golden"
  echo "regenerated golden_complex-arith.txt ($(grep -c '^== ' "$out") problems)"
  exit 0
fi
pass=0; fail=0
ok(){ pass=$((pass+1)); echo "PASS  $1"; }
bad(){ fail=$((fail+1)); echo "FAIL  $1"; }
grep -v '^#' "$golden" > "$T/g.txt"
if diff -u "$T/g.txt" "$out" > "$T/d.txt"; then ok "golden_complex-arith.txt ($(grep -c '^== ' "$out") problems identical)"; else bad "golden_complex-arith.txt"; head -40 "$T/d.txt"; fi
if $py -I "$(W "$root/tools/hostgiac/cxcheck.py")" "$(W "$bin")" "$(W "$corpus")" > "$T/c.txt" 2>&1; then ok "cxcheck: $(tail -2 "$T/c.txt" | head -1)"; else bad "cxcheck"; grep -v '^PASS' "$T/c.txt" | head -30; fi
if $py -I "$(W "$root/tools/hostgiac/cxcheck.py")" --selftest "$(W "$bin")" "$(W "$here/selftest_complex-arith")" > "$T/s.txt" 2>&1; then ok "cxcheck selftest: $(tail -1 "$T/s.txt")"; else bad "cxcheck selftest"; cat "$T/s.txt"; fi
echo "summary: $((pass+fail)) checks, $pass passed, $fail failed"
[ $fail = 0 ]
