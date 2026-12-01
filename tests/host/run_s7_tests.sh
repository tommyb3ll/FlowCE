#!/bin/bash
# Host tests of the Standard 7 steps (src/steps.cc through the host giac binary), one section per task.
# Usage: bash tests/host/run_s7_tests.sh <binary> [--regen]
#   <binary>  the host giac driver ($HG_BUILD/bin/hostgiac-worktree after tools/hostgiac/build.sh worktree)
#   --regen   rewrite tests/host/s7/golden/*.txt from the binary's current output (problems: golden/NAME.in,
#             the corpus's lines without their "# expect:" tag). Only on purpose: the goldens lock behaviour.
# poly-from-zeros (expand(factors), pcoeff([zeros])):
#   1. the golden: the binary's `-S` output of every corpus problem (times stripped), byte for byte
#   2. tools/hostgiac/polyzeroscheck.py on tests/host/s7/corpus_poly-from-zeros.txt: every line of every
#      steps output proved by a second evaluation; refusals checked
#   3. the checker's self-test (wrong outputs it must flag)
# Each PASS/FAIL per case, a summary last, exit status 1 on any failure.
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
sdir=$here/s7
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
export B=$bin ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=0}
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT
trap 'exit 130' INT TERM
export T
pass=0; fail=0
ok(){ pass=$((pass+1)); echo "PASS  $1"; }
bad(){ fail=$((fail+1)); echo "FAIL  $1"; }
one(){
  n=${1%%$'\t'*}; e=${1#*$'\t'}
  timeout 60 "$B" -S -e "$e" 2>&1 | sed -E 's/, [0-9.]+ ms\]$/]/' > "$T/run/$n"
}
export -f one
# runlist <file, one problem per line> <out>: their -S outputs in order
runlist(){
  rm -rf "$T/run"; mkdir -p "$T/run"
  grep -v -E '^(#|[[:space:]]*$)' "$1" | tr -d '\r' | awk '{printf "%05d\t%s\n",NR,$0}' > "$T/list"
  tr '\n' '\0' < "$T/list" | xargs -0 -P "${JOBS:-8}" -I{} bash -c 'one "$1"' _ {}
  cat "$T"/run/[0-9]* > "$2" 2>/dev/null || : > "$2"
}
inputs(){ grep -v -E '^(#|[[:space:]]*$)' "$1" | tr -d '\r' | sed -E 's/[[:space:]]+# expect: .*$//'; }

corpus=$sdir/corpus_poly-from-zeros.txt
inputs "$corpus" > "$T/in.txt"
if [ $regen = 1 ]; then
  cp "$T/in.txt" "$sdir/golden/poly-from-zeros.in"
  runlist "$T/in.txt" "$T/out.txt"
  {
    echo "# golden: the exact -S output of the engine, times stripped (\"[ok, 5 steps, 12 ms]\" is \"[ok, 5 steps]\")."
    echo "# Written by: bash tests/host/run_s7_tests.sh <binary> --regen   (problems: golden/poly-from-zeros.in). Only on purpose."
    cat "$T/out.txt"
  } > "$sdir/golden/poly-from-zeros.txt"
  echo "regenerated golden/poly-from-zeros.txt ($(grep -c '^== ' "$T/out.txt") problems)"
  exit 0
fi

echo "== golden"
if ! cmp -s "$T/in.txt" "$sdir/golden/poly-from-zeros.in"; then bad "golden/poly-from-zeros.in is not the corpus's problems (run --regen)"; fi
runlist "$T/in.txt" "$T/actual.txt"
grep -v '^#' "$sdir/golden/poly-from-zeros.txt" > "$T/expected.txt"
if cmp -s "$T/expected.txt" "$T/actual.txt"; then ok "golden/poly-from-zeros ($(grep -c '^== ' "$T/actual.txt") problems identical)"
else bad "golden/poly-from-zeros"; diff "$T/expected.txt" "$T/actual.txt" | head -20 | sed 's/^/        /'; fi

echo "== polyzeroscheck"
$py -I "$(W "$root/tools/hostgiac/polyzeroscheck.py")" "$(W "$bin")" "$(W "$corpus")" > "$T/c.log" 2>&1
grep -E '^(FAIL|[0-9]+ problems|verified)' "$T/c.log" | sed 's/^/        /'
if grep -q -E '^FAIL' "$T/c.log" || ! grep -q -E '^[0-9]+ problems: .* 0 fail' "$T/c.log"; then bad "polyzeroscheck on corpus_poly-from-zeros.txt"; else ok "polyzeroscheck on corpus_poly-from-zeros.txt"; fi

echo "== selftest"
$py -I "$(W "$root/tools/hostgiac/polyzeroscheck.py")" --selftest "$(W "$bin")" > "$T/self.log" 2>&1
tail -1 "$T/self.log" | sed 's/^/        /'
if grep -q ', 0 mistakes$' "$T/self.log"; then ok "polyzeroscheck self-test"; else grep '^FAIL' "$T/self.log"; bad "polyzeroscheck self-test"; fi

echo "s7 tests: $pass passed, $fail failed"
[ $fail = 0 ]
