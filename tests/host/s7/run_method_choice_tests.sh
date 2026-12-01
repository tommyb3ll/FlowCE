#!/bin/bash
# Host tests of the method-choice reason steps (factor(...): "3 terms, a = 1: two numbers" before each method).
# Usage: bash tests/host/s7/run_method_choice_tests.sh <binary> [--regen]
#   1. tools/hostgiac/factorcheck.py on corpus_method_choice.txt (every reason step proved true, every method has one)
#   2. the -S output of every corpus problem (times stripped) against golden/method_choice.txt
#   --regen rewrites the golden (only on purpose).   Exit status 1 on any failure.
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
bin=; regen=0
for a in "$@"; do case $a in --regen) regen=1 ;; *) bin=$a ;; esac; done
[ -x "$bin" ] || { sed -n '2,3p' "$0"; exit 2; }
bin=$(cd "$(dirname "$bin")" && pwd)/$(basename "$bin")
py=${PYTHON:-}
if [ -z "$py" ]; then
  for c in python3 python; do
    if command -v "$c" >/dev/null 2>&1 && "$c" -c 'import sys; sys.exit(sys.version_info<(3,6))' >/dev/null 2>&1; then py=$c; break; fi
  done
fi
[ -n "$py" ] || { echo "no Python 3 found (set PYTHON)"; exit 2; }
W(){ if command -v cygpath >/dev/null 2>&1; then cygpath -m "$1"; else printf '%s\n' "$1"; fi; }
fail=0; pass=0
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT
export ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=0}
: > "$T/out"
while IFS= read -r line; do
  p=${line%%  #*}; p=$(echo "$p" | tr -d '\r')
  case $p in ''|'#'*) continue ;; esac
  timeout 60 "$bin" -S -e "$p" 2>&1 | sed -E 's/, [0-9.]+ ms\]$/]/' >> "$T/out"
done < "$here/corpus_method_choice.txt"
if [ $regen = 1 ]; then cp "$T/out" "$here/golden/method_choice.txt"; echo "regenerated golden/method_choice.txt"; exit 0; fi
if diff <(tr -d '\r' < "$here/golden/method_choice.txt") "$T/out" > "$T/diff"; then pass=$((pass+1)); echo "PASS  golden/method_choice"; else fail=$((fail+1)); echo "FAIL  golden/method_choice"; head -20 "$T/diff"; fi
if "$py" -I "$(W "$root/tools/hostgiac/factorcheck.py")" "$(W "$bin")" "$(W "$here/corpus_method_choice.txt")" -q > "$T/chk" 2>&1; then pass=$((pass+1)); echo "PASS  corpus_method_choice"; else fail=$((fail+1)); echo "FAIL  corpus_method_choice"; head -20 "$T/chk"; fi
tail -4 "$T/chk" | cut -c1-200
echo "method-choice: $pass passed, $fail failed"
[ $fail = 0 ]
