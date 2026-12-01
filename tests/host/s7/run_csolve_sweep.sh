#!/bin/bash
# The polynomial-equation sweep (csolve-missing-roots): csolve, solve, cfactor and factor of seeded
# random polynomials of degree 2 to 8 whose zeros are known by construction, each answer checked
# without trusting the solver (tools/hostgiac/csweep.py: every value substituted back through the
# plain evaluator, every true zero present, nothing extra, no value twice; F-P = 0 for the factorings).
# Usage: bash tests/host/s7/run_csolve_sweep.sh <binary> [--n N] [--seed S]
#   <binary>  the host giac driver (tools/hostgiac/build.sh worktree: $HG_BUILD/bin/hostgiac-worktree)
#   --n N     problems (default 300, a few minutes); --seed S (default 7)
# The full sweep of the task was --n 2000 --seed 1. Exit status 1 on any failure.
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
bin=; n=300; seed=7
while [ $# -gt 0 ]; do
  case $1 in
    --n) n=$2; shift ;;
    --seed) seed=$2; shift ;;
    *) bin=$1 ;;
  esac
  shift
done
[ -n "$bin" ] || { sed -n '6,8p' "$0"; exit 2; }
[ -x "$bin" ] || { echo "no such binary: $bin"; exit 2; }
py=${PYTHON:-}
if [ -z "$py" ]; then
  for c in python3 python; do
    if command -v "$c" >/dev/null 2>&1 && "$c" -c 'import sys; sys.exit(sys.version_info<(3,6))' >/dev/null 2>&1; then py=$c; break; fi
  done
fi
[ -n "$py" ] || { echo "no Python 3 found (set PYTHON)"; exit 2; }
W(){ if command -v cygpath >/dev/null 2>&1; then cygpath -m "$1"; else printf '%s\n' "$1"; fi; }
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT
if $py -I "$(W "$root/tools/hostgiac/csweep.py")" "$(W "$bin")" --seed "$seed" --n "$n" > "$T/out" 2>&1; then
  echo "PASS  $(tail -1 "$T/out")"; sed 's/^/        /' < <(tail -2 "$T/out" | head -1)
  echo "csolve sweep tests: 1 passed, 0 failed"
else
  echo "FAIL  csolve sweep"; sed 's/^/        /' "$T/out" | head -60
  echo "csolve sweep tests: 0 passed, 1 failed"
  exit 1
fi
