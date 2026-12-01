#!/bin/bash
# Host tests of the Standard 7 homework features (vertex-transform: canonical_form's transformations, degree).
# Usage: bash tests/host/run_s7_tests.sh <binary> [--regen]
#   --regen   rewrite tests/host/s7/golden_*.txt (not the *_before ones, made by the commit before the feature)
# Each corpus (s7/corpus_NAME.txt, one problem per line) against its golden (the binary's -S output, times
# stripped), then tools/hostgiac/vertexcheck.py on corpus_vertex.txt, then the golden-diff proof.
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
bin=; regen=0
for a in "$@"; do case $a in --regen) regen=1 ;; *) bin=$a ;; esac; done
[ -x "$bin" ] || { sed -n '2,5p' "$0"; exit 2; }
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
pass=0; fail=0
run(){ grep -v -E '^(#|[[:space:]]*$)' "$1" | tr -d '\r' | while IFS= read -r e; do timeout 60 "$bin" -S -e "$e" 2>&1 | sed -E 's/, [0-9.]+ ms\]$/]/'; done; }
for n in vertex degree; do
  c=$here/corpus_$n.txt; g=$here/golden_$n.txt
  if [ $regen = 1 ]; then run "$c" > "$g"; fi
  if run "$c" | diff -q - "$g" >/dev/null; then pass=$((pass+1)); echo "PASS  golden_$n.txt"; else fail=$((fail+1)); echo "FAIL  golden_$n.txt"; fi
done
if out=$("$py" -I "$(W "$root/tools/hostgiac/vertexcheck.py")" "$(W "$bin")" "$(W "$here/corpus_vertex.txt")"); then pass=$((pass+1)); echo "PASS  vertexcheck: $out"; else fail=$((fail+1)); echo "FAIL  vertexcheck: $out"; fi
# (the golden-diff proof, tools/hostgiac/vertex_diff_proof.py, compares against b9ef9ea: it held on the branch alone; later merges change the same goldens on purpose)
echo "$out" | tail -8
# the steps chip's gate for degree( (needs HG_BUILD, the host build dir)
if out=$(sh "$here/../factor_able/run_able_tests.sh" "$here/../factor_able/cases_degree.txt" 2>&1 | tail -1) && case $out in *" 0 failed") true ;; *) false ;; esac; then pass=$((pass+1)); echo "PASS  able gate: $out"; else fail=$((fail+1)); echo "FAIL  able gate: $out"; fi
echo "s7 tests: $pass passed, $fail failed"
[ $fail = 0 ]
