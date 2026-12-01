#!/bin/bash
# Host tests of the Standard 7 features (src/steps.cc through the host giac binary).
# Usage: bash tests/host/s7/run_complete_square.sh <binary> [--regen]
#   <binary>  the host giac driver (tools/hostgiac/build.sh worktree: $HG_BUILD/bin/hostgiac-worktree)
#   --regen   rewrite the goldens in tests/host/s7/golden (only on purpose)
# complete-square: tools/hostgiac/cscheck.py on tests/host/s7/corpus_complete_square.txt (every line of
#   the second method of solve(quadratic) an equivalent equation, the final roots checked against the
#   problem and the console) and the golden of that method's -S output.
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
bin=; regen=
for a in "$@"; do case $a in --regen) regen=--regen ;; *) bin=$a ;; esac; done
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
mkdir -p "$here/golden"
export ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=0}
$py -I "$(W "$root/tools/hostgiac/cscheck.py")" "$(W "$bin")" "$(W "$here/corpus_complete_square.txt")" -q \
  --golden "$(W "$here/golden/complete_square.txt")" $regen
