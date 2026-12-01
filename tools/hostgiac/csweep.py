#!/usr/bin/env python3
"""Polynomial-equation sweep (Algebra 2 Standard 7): csolve, solve, cfactor and factor of polynomials
whose zeros are known by construction, checked without trusting the solver.

usage: csweep.py <binary> [--seed S] [--n N] [--list] [-v]
  <binary>  the host giac driver (tools/hostgiac/build.sh worktree: $HG_BUILD/bin/hostgiac-worktree)
  --seed S  the generator's seed (default 1); --n N problems (default 300)
  --list    print the generated problems and their zeros, run nothing
  -v        print every problem's answers, not only the failures

Each problem is a product of factors drawn from what an Algebra 2 class sets (linear factors with
integer and fractional roots, x^k, x^2+k, a*x^2+c, irreducible quadratics, x^2-k with k not a square,
quadratics with irrational real roots, x^n-a^n and x^n+a^n for n = 3, 4, 6, 8, repeated factors, a
leading coefficient), multiplied out in exact integer arithmetic, typed expanded as `P=0` or with some
terms moved to the right side. The zeros of every factor are known in closed form, so the multiset of
complex zeros is known (as complex numbers, cmath) before giac is asked anything.

For each problem the console's answers (`-k -p`, the FlowCE answer path) of csolve(EQ), solve(EQ),
cfactor(P) and factor(P) are checked, through the plain evaluator (`-p`), never through the solver:
  csolve   every value v: exact (no decimals: every generated zero has an exact form); subst(P,x,v) is 0 by normal or simplify (exact; else, counted apart, |P(v)|
           below 1e-9 of the size of P's terms: the nested radicals of x^5+5 that normal cannot), and evalf(v) is one of the true zeros;
           no value twice; every distinct true zero is among the values (count = distinct zeros)
  solve    the same against the real zeros only, or all the complex zeros when there is no real one (3.0;
           with more than six of them 3.0 answers "no solution": counted apart, solve_cap)
  cfactor  normal(F-P) is 0 (exact)
  factor   normal(F-P) is 0 (exact)
Output: FAIL lines (problem, which answer, why, the answer), then counts per check and per family
(the family is the shape of the polynomial: its factor kinds). Exit 1 on any failure.
"""
import cmath, math, os, random, re, subprocess, sys, tempfile
from fractions import Fraction

TOL = 1e-7
STATS = dict(exact=0, numeric=0)
MAXC = 400  # the largest coefficient of a generated polynomial


def pmul(a, b):  # polynomials as integer coefficient lists, highest degree first
    r = [0] * (len(a) + len(b) - 1)
    for i, u in enumerate(a):
        for j, v in enumerate(b):
            r[i + j] += u * v
    return r


def ptext(c, ascending=False):
    """giac text of the polynomial c (highest first), e.g. 2*x^3-x+5"""
    n = len(c) - 1
    terms = []
    for i, a in enumerate(c):
        if a == 0:
            continue
        d = n - i
        mono = '' if d == 0 else 'x' if d == 1 else 'x^%d' % d
        if d == 0:
            s = str(abs(a))
        elif abs(a) == 1:
            s = mono
        else:
            s = '%d*%s' % (abs(a), mono)
        terms.append(('-' if a < 0 else '+', s))
    if ascending:
        terms.reverse()
    if not terms:
        return '0'
    out = ('-' if terms[0][0] == '-' else '') + terms[0][1]
    for sg, s in terms[1:]:
        out += sg + s
    return out


def nth_roots(a, n):  # the n zeros of x^n - a (a real)
    r = abs(a) ** (1.0 / n)
    t0 = 0.0 if a > 0 else math.pi
    return [r * cmath.exp(1j * (t0 + 2 * math.pi * k) / n) for k in range(n)]


def factor_lib(rng):
    """one random factor: (kind, coefficients, zeros [complex], real flags)"""
    k = rng.choice(['lin', 'lin', 'lin', 'frac', 'x', 'sqplus', 'asqplus', 'cquad', 'sqminus', 'rquad', 'binom'])
    if k == 'lin':
        r = rng.randint(-6, 6)
        if r == 0:
            r = 1
        return 'lin', [1, -r], [complex(r)]
    if k == 'x':
        return 'x', [1, 0], [0j]
    if k == 'frac':
        q = rng.randint(2, 5)
        while True:
            p = rng.randint(-7, 7)
            if p and math.gcd(p, q) == 1:
                break
        return 'frac', [q, -p], [complex(p / q)]
    if k == 'sqplus':  # x^2+k
        c = rng.randint(1, 25)
        return 'sqplus', [1, 0, c], [1j * math.sqrt(c), -1j * math.sqrt(c)]
    if k == 'asqplus':  # a*x^2+c
        a, c = rng.randint(2, 9), rng.randint(1, 16)
        return 'asqplus', [a, 0, c], [1j * math.sqrt(c / a), -1j * math.sqrt(c / a)]
    if k == 'cquad':  # a*x^2+b*x+c, b^2<4ac
        while True:
            a, b, c = rng.choice([1, 1, 1, 2, 3]), rng.randint(-6, 6), rng.randint(1, 13)
            if b * b < 4 * a * c and b:
                break
        d = cmath.sqrt(b * b - 4 * a * c)
        return 'cquad', [a, b, c], [(-b + d) / (2 * a), (-b - d) / (2 * a)]
    if k == 'sqminus':  # x^2-k, k not a square
        c = rng.choice([2, 3, 5, 6, 7, 8, 10, 11, 12, 13])
        return 'sqminus', [1, 0, -c], [complex(math.sqrt(c)), complex(-math.sqrt(c))]
    if k == 'rquad':  # x^2+b*x+c, b^2-4c > 0 and not a square
        while True:
            b, c = rng.randint(-6, 6), rng.randint(-8, 8)
            D = b * b - 4 * c
            if D > 0 and int(math.isqrt(D)) ** 2 != D:
                break
        d = math.sqrt(D)
        return 'rquad', [1, b, c], [complex((-b + d) / 2), complex((-b - d) / 2)]
    n = rng.choice([3, 3, 4, 4, 6, 8])
    a = rng.choice([1, 1, 2, 3]) if n < 6 else rng.choice([1, 2]) if n == 6 else rng.choice([1, 2])
    s = rng.choice([-1, 1])
    c = [1] + [0] * (n - 1) + [s * a ** n]  # x^n + s*a^n, zeros: n-th roots of -s*a^n
    return 'binom%d%s' % (n, '+' if s > 0 else '-'), c, nth_roots(-s * a ** n, n)


def generate(seed, count):
    rng = random.Random(seed)
    out, seen = [], set()
    tries = 0
    while len(out) < count and tries < count * 50:
        tries += 1
        poly, zeros, kinds, deg = [1], [], [], 0
        nf = rng.choice([1, 2, 2, 3, 3, 4])
        if rng.random() < 0.2:  # two terms: x^k*(x^n+-c) (x^5-x, x^6-16x^2, x^7+x)
            n, nf = rng.randint(2, 7), 0
            k = rng.randint(0, 8 - n)
            a = rng.choice([1, 1, 2, 3])
            c = rng.choice([a ** n, a ** n, 2, 3, 5])
            s = rng.choice([-1, 1])
            poly = [1] + [0] * (n - 1) + [s * c] + [0] * k
            zeros = nth_roots(-s * c, n) + [0j] * k
            deg = n + k
            kinds.append('x^k*(x^%d%sc)%s' % (n, '+' if s > 0 else '-', ',k>0' if k else ''))
        for _ in range(nf):
            kind, c, z = factor_lib(rng)
            m = rng.choice([1, 1, 1, 1, 2, 2, 3])
            if deg + m * (len(c) - 1) > 8:
                m = 1
            if deg + m * (len(c) - 1) > 8:
                continue
            for _ in range(m):
                poly = pmul(poly, c)
                zeros += z
            deg += m * (len(c) - 1)
            kinds.append(kind + ('^%d' % m if m > 1 else ''))
        if deg < 2:
            continue
        lead = rng.choice([1, 1, 1, 1, -1, 2, 3])
        poly = [lead * a for a in poly]
        if max(abs(a) for a in poly) > MAXC:  # (a class's small coefficients)
            continue
        # an equation: P=0, or some terms on the right side (x^5=x)
        n = len(poly) - 1
        if rng.random() < 0.7 or sum(1 for a in poly if a) < 2:
            eq = ptext(poly) + '=0'
        else:
            left, right = list(poly), [0] * len(poly)
            nz = [i for i, a in enumerate(poly) if a]
            for i in nz[1:]:
                if rng.random() < 0.5:
                    right[i], left[i] = -poly[i], 0
            if not any(right):
                right[nz[-1]], left[nz[-1]] = -poly[nz[-1]], 0
            eq = ptext(left) + '=' + ptext(right)
        P = ptext(poly)
        if P in seen:
            continue
        seen.add(P)
        fam = '*'.join(sorted(kinds))
        v = 'x'
        if rng.random() < 0.1:  # another letter (csolve(t^5-t=0), solve(y^2=9): solved for x before)
            v = rng.choice(['t', 'y', 'z'])
            eq, P = eq.replace('x', v), P.replace('x', v)
        if rng.random() < 0.1:  # csolve(P) without =0
            eq = P
        out.append(dict(eq=eq, P=P, zeros=zeros, fam=fam, v=v, coef=poly))
    return out


def split_top(s, sep):
    parts, depth, cur = [], 0, ''
    for ch in s:
        if ch in '([':
            depth += 1
        elif ch in ')]':
            depth -= 1
        if ch == sep and depth == 0:
            parts.append(cur)
            cur = ''
        else:
            cur += ch
    parts.append(cur)
    return [p.strip() for p in parts]


def run_batch(binary, lines, console):
    """{expression: printed result} of the lines, through -k -p (console) or -p (plain), in chunks
    (the driver reads at most 8191 expressions) run 4 at a time"""
    from concurrent.futures import ThreadPoolExecutor
    chunks = [lines[i:i + 1000] for i in range(0, len(lines), 1000)]
    res = {}
    with ThreadPoolExecutor(4) as ex:
        for r in ex.map(lambda c: run_chunk(binary, c, console), chunks):
            for k, v in r.items():
                res.setdefault(k, v)
    return res


def run_chunk(binary, lines, console):
    fd, path = tempfile.mkstemp(suffix='.txt', text=True)
    with os.fdopen(fd, 'w', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    try:
        args = [binary] + (['-k'] if console else []) + ['-p', '-f', path]
        p = subprocess.run(args, capture_output=True, timeout=3600, cwd=tempfile.gettempdir())
    finally:
        os.unlink(path)
    res = {}
    for line in p.stdout.decode('utf-8', 'replace').split('\n'):
        line = line.rstrip('\r')
        if ' -> ' in line:
            e, r = line.split(' -> ', 1)
            res.setdefault(e, r)
    return res


def values(ans, v='x'):
    """the values of a console answer x=a, x=b ('no solution': none); None if not of that shape"""
    if ans is None:
        return None
    if ans.strip() == 'no solution':
        return []
    vals = []
    for part in split_top(ans, ','):
        if not part.startswith(v + '='):
            return None
        vals.append(part[2:])
    return vals


def nested(val):
    """a radical inside a radical (x^5+5's 5^(1/5)*(i/4*sqrt(2*(-sqrt(5)+5))+...), x^4-2's sqrt(sqrt(2))):
    normal of P there ran for many minutes; such values are checked in decimals only"""
    return re.search(r'sqrt\([^)]*sqrt', val) is not None


def near(z, w):
    """the same zero: giac prints 6 significant digits; the generated zeros are far further apart"""
    return abs(z - w) < 2e-4 * max(1.0, abs(z))


def distinct(zs, printed=0):
    out = []
    for z in zs:
        if not any((near(z, w) if printed else abs(z - w) < TOL) for w in out):
            out.append(z)
    return out


def main():
    a = sys.argv[1:]
    if not a:
        print(__doc__)
        return 2
    binary = a[0]
    seed = int(a[a.index('--seed') + 1]) if '--seed' in a else 1
    n = int(a[a.index('--n') + 1]) if '--n' in a else 300
    verbose = '-v' in a
    probs = generate(seed, n)
    if '--list' in a:
        for p in probs:
            print('%s   [%s]  %s' % (p['eq'], p['fam'], ' '.join('%.4g%+.4gi' % (z.real, z.imag) for z in p['zeros'])))
        return 0
    cmds = []
    for p in probs:
        p['cmd'] = dict(csolve='csolve(%s)' % p['eq'], solve='solve(%s)' % p['eq'], cfactor='cfactor(%s)' % p['P'], factor='factor(%s)' % p['P'])
        cmds += list(p['cmd'].values())
    con = run_batch(binary, cmds, True)
    # the plain checks
    plain = []
    for p in probs:
        p['vals'] = {}
        for kind in ('csolve', 'solve'):
            vs = values(con.get(p['cmd'][kind]), p['v'])
            p['vals'][kind] = vs
            for val in vs or []:
                if not nested(val):
                    plain.append('normal(subst(%s,%s,%s))' % (p['P'], p['v'], val))
                plain.append('evalf([re(%s),im(%s)])' % (val, val))
        for kind in ('cfactor', 'factor'):
            ans = con.get(p['cmd'][kind])
            if ans is not None:
                plain.append('normal((%s)-(%s))' % (ans, p['P']))
    pl = run_batch(binary, plain, False)
    # second pass, only for the values normal did not prove 0: simplify (2*exp(i*pi/8): normal leaves
    # exp(...)^8), else |P(v)| in decimals (the nested radicals of x^5+5)
    more = []
    for p in probs:
        for kind in ('csolve', 'solve'):
            for val in p['vals'][kind] or []:
                if pl.get('normal(subst(%s,%s,%s))' % (p['P'], p['v'], val)) != '0':
                    if not nested(val):
                        more.append('simplify(subst(%s,%s,%s))' % (p['P'], p['v'], val))
                    more.append('evalf(abs(subst(%s,%s,%s)))' % (p['P'], p['v'], val))
    pl.update(run_batch(binary, more, False))
    fails, fam_total, fam_fail, kind_fail = [], {}, {}, {}
    for p in probs:
        P = p['P']
        allz = distinct(p['zeros'])
        realz = [z for z in allz if abs(z.imag) < TOL]
        bad = []
        for kind, truth in (('csolve', allz), ('solve', realz or allz)): # (port30: 3.0's solve answers the complex zeros when there is no real one)
            if kind == 'solve' and not realz and len(allz) > 6 and (con.get(p['cmd'][kind]) or '').strip() == 'no solution':
                STATS['solve_cap'] = STATS.get('solve_cap', 0) + 1 # (3.0's answer.cc complex_solutions: more than six values: "no solution")
                continue
            vals = p['vals'][kind]
            ans = con.get(p['cmd'][kind])
            if vals is None:
                bad.append((kind, 'not a list of x=... values', ans))
                continue
            got, why = [], []
            for val in vals:
                ex = pl.get('normal(subst(%s,%s,%s))' % (P, p['v'], val))
                nv = pl.get('evalf([re(%s),im(%s)])' % (val, val), '')
                m = re.match(r'^\[([-0-9.e+]+), ([-0-9.e+]+)\]$', nv)
                if not m:
                    why.append('%s: not a number (%s)' % (val, nv))
                    continue
                z = complex(float(m.group(1)), float(m.group(2)))
                got.append(z)
                if re.search(r'\d\.\d|\de-?\d', val):  # (every generated zero is exact)
                    why.append('%s: a decimal value' % val)
                if ex == '0' or pl.get('simplify(subst(%s,%s,%s))' % (P, p['v'], val)) == '0':
                    STATS['exact'] += 1
                    continue
                # not proved 0 exactly: |P(v)| small against the size of P's terms at v
                av = pl.get('evalf(abs(subst(%s,%s,%s)))' % (P, p['v'], val), '')
                scale = sum(abs(c) for c in p['coef']) * max(1.0, abs(z)) ** (len(p['coef']) - 1)
                try:
                    ok = float(av) < 1e-9 * scale
                except ValueError:
                    ok = False
                if ok:
                    STATS['numeric'] += 1
                else:
                    why.append('%s: P(v) = %s' % (val, ex))
            if len(distinct(got, 1)) != len(got):
                why.append('a value twice')
            miss = [z for z in truth if not any(near(z, g) for g in got)]
            extra = [g for g in got if not any(near(z, g) for z in truth)]
            if miss:
                why.append('%d of %d zeros missing (%s)' % (len(miss), len(truth), ', '.join('%.4g%+.4gi' % (z.real, z.imag) for z in miss)))
            if extra:
                why.append('extra values (%s)' % ', '.join('%.4g%+.4gi' % (z.real, z.imag) for z in extra))
            if why:
                bad.append((kind, '; '.join(why), ans))
        for kind in ('cfactor', 'factor'):
            ans = con.get(p['cmd'][kind])
            r = pl.get('normal((%s)-(%s))' % (ans, P)) if ans is not None else None
            if r != '0':
                bad.append((kind, 'F-P = %s' % r, ans))
        fam_total[p['fam']] = fam_total.get(p['fam'], 0) + 1
        if bad:
            fam_fail[p['fam']] = fam_fail.get(p['fam'], 0) + 1
            for kind, why, ans in bad:
                kind_fail[kind] = kind_fail.get(kind, 0) + 1
                fails.append('FAIL  %s  [%s]  %s: %s\n        answer: %s' % (p['eq'], p['fam'], kind, why, ans))
        if verbose:
            print('%s  [%s]' % (p['eq'], p['fam']))
            for kind in ('csolve', 'solve', 'cfactor', 'factor'):
                print('    %-8s %s' % (kind, con.get(p['cmd'][kind])))
    for f in fails:
        print(f)
    nfailp = sum(fam_fail.values())
    print('failing families (problems failing / generated):')
    for fam in sorted(fam_fail, key=lambda f: -fam_fail[f]):
        print('  %4d / %-4d %s' % (fam_fail[fam], fam_total[fam], fam))
    print('failures per answer: ' + (', '.join('%s %d' % kv for kv in sorted(kind_fail.items())) or 'none'))
    print('values checked: %d proved zeros exactly (normal or simplify), %d only numerically (|P(v)| < 1e-9 of its terms); solve with no real zero and more than six complex ones answered "no solution" (3.0): %d' % (STATS['exact'], STATS['numeric'], STATS.get('solve_cap', 0)))
    print('csolve sweep (seed %d): %d problems, %d passed, %d failed' % (seed, len(probs), len(probs) - nfailp, nfailp))
    return 1 if nfailp else 0


if __name__ == '__main__':
    sys.exit(main())
