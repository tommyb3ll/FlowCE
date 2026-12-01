#!/bin/bash
# Host tests of the complex-zeros steps (csolve, cfactor: src/steps.cc through the host giac binary).
# Usage: bash tests/host/s7/run_complex_zeros.sh <binary> [--regen]
#   <binary>  the host giac driver (tools/hostgiac/build.sh worktree: $HG_BUILD/bin/hostgiac-worktree)
#   --regen   rewrite golden/complex-zeros.txt from the binary's current output. Only on purpose.
# What it runs, PASS/FAIL per part, a summary last, exit status 1 on any failure:
#   1. the corpus (corpus_complex-zeros.txt) against golden/complex-zeros.txt: the `-S` output of each
#      problem, times stripped ("[ok, 5 steps, 12 ms]" is "[ok, 5 steps]"), in the corpus's order
#   2. tools/hostgiac/czcheck.py on the corpus: every step proved by the plain evaluator, the zeros
#      counted against the degree, the last line the console's answer, refused problems without steps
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
py=${PYTHON:-}
if [ -z "$py" ]; then
  for c in python3 python; do
    if command -v "$c" >/dev/null 2>&1 && "$c" -c 'import sys; sys.exit(sys.version_info<(3,6))' >/dev/null 2>&1; then py=$c; break; fi
  done
fi
[ -n "$py" ] || { echo "no Python 3 found (set PYTHON)"; exit 2; }
W(){ if command -v cygpath >/dev/null 2>&1; then cygpath -m "$1"; else printf '%s\n' "$1"; fi; }
corpus=$here/corpus_complex-zeros.txt gold=$here/golden/complex-zeros.txt
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT
pass=0; fail=0
grep -v -E '^(#|[[:space:]]*$)' "$corpus" | tr -d '\r' | while IFS= read -r e; do
  timeout 60 "$bin" -S -e "$e" 2>&1 || echo "== $e   [TIMEOUT or crash]"
done | sed -E 's/, [0-9.]+ ms\]$/]/' > "$T/out"
if [ $regen = 1 ]; then mkdir -p "$here/golden"; cp "$T/out" "$gold"; echo "regenerated $gold"; fi
tr -d '\r' < "$gold" > "$T/gold" # (a CRLF checkout of the golden)
if cmp -s "$T/out" "$T/gold"; then pass=$((pass+1)); echo "PASS  golden complex-zeros ($(grep -c '^== ' "$gold") problems, $(wc -l < "$gold") lines identical)"
else fail=$((fail+1)); echo "FAIL  golden complex-zeros"; diff "$T/gold" "$T/out" | head -40 | sed 's/^/        /'; fi
if $py -I "$(W "$root/tools/hostgiac/czcheck.py")" "$(W "$bin")" "$(W "$corpus")" -q > "$T/chk" 2>&1; then
  pass=$((pass+1)); echo "PASS  czcheck: $(tail -2 "$T/chk" | head -1)"
else fail=$((fail+1)); echo "FAIL  czcheck"; sed 's/^/        /' "$T/chk"; fi
tail -1 "$T/chk" | sed 's/^/        /'
echo "complex-zeros tests: $pass passed, $fail failed"
[ $fail = 0 ]
