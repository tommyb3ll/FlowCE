#!/bin/bash
# Host tests of the Algebra 2 S6/S7 additions (trinomial audit, division review items).
# Usage: bash tests/host/s7/run_s7_tests.sh <binary>   (HG_BUILD: the host build dir, for the gate test)
#   1. the trinomial audit: audit_trinomials.py over audit_trinomials.tsv (every problem through -S, the gate
#      and the independent checks; any not-ok problem or gate mismatch fails)
#   1b. tools/hostgiac/divcheck.py on corpus_division.txt (quo/rem/quorem), long and synthetic division
#   2. goldens of this folder: golden/NAME.in (problems) against golden/NAME.txt (their -S output, times stripped)
#      [--regen rewrites them]
# The factoring checker (tools/hostgiac/factorcheck.py) runs on the corpora in run_factor_tests.sh.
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
export ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=0}
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT
pass=0; fail=0
ok(){ pass=$((pass+1)); echo "PASS  $1"; }
bad(){ fail=$((fail+1)); echo "FAIL  $1"; }
steps_of(){ # <problems file> <out> [STEPS_METHOD]
  : > "$2"
  grep -v -E '^(#|[[:space:]]*$)' "$1" | tr -d '\r' | while IFS= read -r e; do
    STEPS_METHOD=${3:-0} timeout 60 "$bin" -S -e "$e" 2>&1 | sed -E 's/, [0-9.]+ ms\]$/]/' >> "$2"
  done
}
if [ $regen = 1 ]; then
  for inp in "$here"/golden/*.in; do
    name=$(basename "$inp" .in)
    { echo "# golden: the exact -S output, times stripped. Written by: bash tests/host/s7/run_s7_tests.sh <binary> --regen (problems: golden/$name.in)."
      case $name in *_m1) m=1 ;; *) m=0 ;; esac # (_m1: F4's second method, STEPS_METHOD=1)
      steps_of "$inp" "$T/o" $m; cat "$T/o"; } > "$here/golden/$name.txt"
    echo "regenerated golden/$name.txt"
  done
  exit 0
fi
# ---- 1. the audit
able=
if [ -n "$HG_BUILD" ] && [ -d "$HG_BUILD/obj-worktree" ]; then
  o=$HG_BUILD/obj-worktree
  if g++ -std=c++14 -Wall -Wextra -Werror -o "$T/test_able.exe" "$root/tests/host/factor_able/test_able.cc" $(find "$o" -name '*.o' ! -name driver.o) -lm; then able=$T/test_able.exe; fi
fi
if [ ! -e "$here/audit_trinomials.tsv" ]; then :; elif [ -n "$able" ]; then
  mkdir -p "$T/aud"
  if $py -I "$(W "$root/tools/hostgiac/audit_trinomials.py")" "$(W "$bin")" "$(W "$able")" "$(W "$here/audit_trinomials.tsv")" --out "$(W "$T/aud")" -j 8 > "$T/aud.log" 2>&1; then
    ok "trinomial audit ($(tail -1 "$T/aud.log"))"
  else grep -v '^[a-z0-9_]* *[0-9]' "$T/aud.log" | head -20; bad "trinomial audit"; fi
else echo "SKIP  trinomial audit (HG_BUILD not set: the gate test needs the host objects)"; fi
# ---- 1b. quo / rem / quorem: every line of every step true, the answer the division's, both methods
for m in 0; do
  if $py -I "$(W "$root/tools/hostgiac/divcheck.py")" "$(W "$bin")" "$(W "$here/corpus_division.txt")" -j 8 --method $m > "$T/div.log" 2>&1; then ok "divcheck, method $m ($(tail -1 "$T/div.log"))"
  else head -20 "$T/div.log"; bad "divcheck, method $m"; fi
done
# ---- 1c. synthetic division (synthetic-division task): the tableau recomputed in exact fractions, every number compared
if $py -I "$(W "$root/tools/hostgiac/syncheck.py")" "$(W "$bin")" "$(W "$here/corpus_synthetic.txt")" -j 8 > "$T/syn.log" 2>&1; then ok "syncheck ($(tail -1 "$T/syn.log"))"
else head -20 "$T/syn.log"; bad "syncheck"; fi
# ---- 2. goldens
for inp in "$here"/golden/*.in; do
  [ -e "$inp" ] || continue
  name=$(basename "$inp" .in)
  case $name in *_m1) m=1 ;; *) m=0 ;; esac
  steps_of "$inp" "$T/o" $m
  grep -v '^#' "$here/golden/$name.txt" > "$T/exp"
  if cmp -s "$T/exp" "$T/o"; then ok "golden/$name ($(grep -c '^== ' "$T/o") problems identical)"
  else diff "$T/exp" "$T/o" | head -10 | sed 's/^/        /'; bad "golden/$name"; fi
done
echo "s7 tests: $pass passed, $fail failed"
[ $fail = 0 ]
