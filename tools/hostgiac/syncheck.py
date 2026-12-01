#!/usr/bin/env python3
"""synthetic division steps checker (synthetic-division task), independent of src/steps.cc.
usage: syncheck.py <binary> <corpus> [-j N]
Each problem (propfrac((N)/(D)), quo/rem/quorem(N,D), one per line, # comments) runs as `<binary> -S -e P` with STEPS_METHOD=1
(the second method). A line ending "# nosynth" must not offer synthetic division; the others must. Checks, with exact
fractions (Python `fractions`, nothing taken from the engine but the text it prints):
  - c = -b/a for the divisor a x + b; the coefficient row of N has every power (0 for a missing one);
  - the tableau is recomputed here (bring down, c times the last sum, add): the last table printed must equal it cell
    for cell, every earlier table must be a part of it (same cells, fewer filled, c and the coefficients unchanged);
  - each "c*b=p,k+p=s" line shows the numbers of its column;
  - the line that reads the bottom row, the "divide by a" line, the check or factor line, and the console's answer
    are true identities (9 points, beyond the degree); the factor title appears iff the remainder is 0;
  - N = D*Q + R, with Q and R computed here, through `<binary> -p` (normal(...) is 0).
Exit 1 on any FAIL."""
import re, subprocess, sys, os
from fractions import Fraction as F
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from divcheck import poly_of, divide, prep, ev  # (the text -> polynomial helpers, exact)

PTS = [F(k, 7) for k in (-23, -11, -5, -2, 1, 3, 9, 17, 29)]


def num(t):
    t = t.strip()
    return None if t == 'undef' else F(t)


def split_top(s, ch):
    d = 0
    for i in range(len(s) - 1, -1, -1):
        if s[i] == ')':
            d += 1
        elif s[i] == '(':
            d -= 1
        elif s[i] == ch and d == 0:
            return s[:i], s[i + 1:]
    return None


def problem_polys(prob):
    m = re.fullmatch(r'(propfrac|quo|rem|quorem)\((.*)\)', prob)
    cmd, inner = m.group(1), m.group(2)
    a, b = split_top(inner, '/' if cmd == 'propfrac' else ',')
    return cmd, poly_of(prep(a)), poly_of(prep(b))


def tables(out):
    res = []
    for m in re.finditer(r'\[\[(.*?)\]\]', out, re.S):
        rows = m.group(1).split('],')
        res.append([[num(c) for c in r.strip('[] \n').split(',')] for r in rows])
    return res


def evi(t, x):
    return ev(t.replace(' ', ''), x)


def eqs_true(math):
    """every A=B of a line, as an identity in x"""
    for eq in re.split(r',(?=\s*[-(\dx])', math):
        sides = eq.split('=')
        if len(sides) < 2:
            continue
        for p in PTS:
            vals = [evi(s, p) for s in sides]
            if any(v != vals[0] for v in vals):
                return eq
    return None


def run(binary, prob, extra=()):
    env = dict(os.environ)
    env['STEPS_METHOD'] = '1'
    return subprocess.run([binary] + list(extra) + ['-e', prob], capture_output=True, text=True, timeout=120,
                          errors='replace', env=env).stdout


def ptext2(c):  # coefficients low..high -> text in x for ev
    return '+'.join('(%s)*x**%d' % (str(v), k) for k, v in enumerate(c)).replace('**', '^') or '0'


def ptext(c):  # coefficients low..high -> text for giac
    return '+'.join('(%s)*x^%d' % (str(v), k) for k, v in enumerate(c) if v != 0) or '0'


def check(binary, line):
    nos = '# nosynth' in line
    prob = line.split('  #')[0].strip()
    out = run(binary, prob, ['-S'])
    hdr = [l for l in out.splitlines() if l.strip().startswith('method ')]
    synth = any('synthetic division' in h for h in hdr)
    if nos:
        return ('FAIL', 'synthetic division offered') if synth else ('PASS', '')
    if not synth:
        return 'FAIL', 'synthetic division not offered (%s)' % (hdr[0].strip() if hdr else 'no method line')
    cmd, n0, d0 = problem_polys(prob)
    # the polynomials the steps divide: the text of "Write c" (D = 0) and the left side of the check line (N). With fractions
    # typed, giac clears them (x^3/2-x+1/3 over x-2 is (3x^3-6x+2)/(6x-12): the console's own form); the same fraction is required
    sc0 = [l for l in out.splitlines() if l.strip().startswith('Write c')]
    ck = [l for l in out.splitlines() if l.startswith('  ') and (l.strip().startswith('Check:') or l.strip().startswith('The remainder is 0'))]
    if not sc0 or not ck:
        return 'FAIL', 'no Write c or check line'
    d = poly_of(prep(sc0[0].split(':  ', 1)[1].split('=0')[0]))
    n = poly_of(prep(ck[0].split(':  ', 1)[1].split('=', 1)[0]))
    for p in PTS:
        if evi(ptext2(n), p) * evi(ptext2(d0), p) != evi(ptext2(n0), p) * evi(ptext2(d), p):
            return 'FAIL', 'the steps divide a different fraction'
    if len(d) != 2 or len(n) < 2:
        return 'FAIL', 'corpus problem is not a linear divisor'
    a, b = d[1], d[0]
    c = -b / a
    cn = list(reversed(n))  # high to low, every power
    N = len(cn)
    r1 = [None] * N
    r2 = [None] * N
    r2[0] = cn[0]
    for k in range(1, N):
        r1[k] = c * r2[k - 1]
        r2[k] = cn[k] + r1[k]
    tabs = tables(out)
    if len(tabs) != N + 1:
        return 'FAIL', 'expected %d tables, found %d' % (N + 1, len(tabs))
    want = [[c] + cn, [None] + r1, [None] + r2]
    want[0] = [c] + cn
    # (the printed rows have c at the left of row 0 and an empty cell at the left of rows 1 and 2)
    if tabs[-1] != want:
        return 'FAIL', 'last table %r is not the tableau %r' % (tabs[-1], want)
    for t in tabs:
        if len(t) != 3 or t[0] != want[0]:
            return 'FAIL', "a table's first row is not c and the coefficients (every power, 0 for a missing one)"
        for ri in (1, 2):
            for x, y in zip(t[ri], want[ri]):
                if x is not None and x != y:
                    return 'FAIL', 'a table cell differs from the tableau'
    fills = [sum(x is not None for x in t[2]) for t in tabs]
    if fills != sorted(fills) or fills[-1] != N:
        return 'FAIL', 'tables do not fill from left to right'
    mul = [l for l in out.splitlines() if l.strip().startswith('Multiply by c')]
    if len(mul) != N - 1:
        return 'FAIL', '%d multiply lines for %d columns' % (len(mul), N - 1)
    for k, l in enumerate(mul, 1):
        m = re.match(r'\s*Multiply by c, add down the column:\s+(.*)\*(.*)=(.*),(.*)\+(.*)=(.*)$', l)
        if not m:
            return 'FAIL', 'cannot read ' + l
        v = [evi(g, 0) for g in m.groups()]
        if v != [c, r2[k - 1], r1[k], cn[k], r1[k], r2[k]]:
            return 'FAIL', 'column %d line shows %s' % (k, [str(x) for x in v])
    sc = [l for l in out.splitlines() if l.strip().startswith('Write c')]
    if not sc or evi(re.split(r'x=', sc[0])[-1], 0) != c:
        return 'FAIL', 'c is not written as %s' % c
    Q1 = list(reversed(r2[:-1]))
    Rr = r2[-1]
    q, r = divide(n, d)
    Q = [v / a for v in Q1]
    if Q != q + [F(0)] * (len(Q) - len(q)) or r != ([Rr] if Rr else []):
        return 'FAIL', 'tableau quotient/remainder differ from exact division'
    body = [l for l in out.splitlines() if l.startswith('  ') and not l.startswith('   ') and ':  ' in l]
    titles = [l.split(':  ', 1)[0].strip() for l in body]
    for l in body:
        t, math = l.split(':  ', 1)
        if t.strip().startswith(('Bottom row', 'Divide the quotient', 'Check:', 'The remainder is 0')):
            bad = eqs_true(math.strip())
            if bad:
                return 'FAIL', 'false line: ' + bad
    last = titles[-1]
    if Rr == 0 and not last.startswith('The remainder is 0: the divisor is a factor'):
        return 'FAIL', 'remainder 0 but the last step is "%s"' % last
    if Rr != 0 and not last.startswith('Check:'):
        return 'FAIL', 'remainder not 0 but the last step is "%s"' % last
    if (a != 1) != any(t.startswith('Divide the quotient') for t in titles):
        return 'FAIL', 'the divide-by-a step is %s' % ('missing' if a != 1 else 'present')
    ans = [l for l in out.splitlines() if l.startswith('   FlowCE answer:')]
    if cmd == 'propfrac':
        if not ans:
            return 'FAIL', 'no answer line'
        txt = ans[0].split(':', 1)[1].split('~')[0].strip()
        for p in PTS:
            if evi(txt, p) != evi(ptext2(n0), p) / evi(ptext2(d0), p):
                return 'FAIL', 'answer is not N/D'
    expr = 'normal((%s)-((%s)*(%s)+(%s)))' % (ptext(n), ptext(d), ptext(Q), str(Rr))
    z = run(binary, expr, ['-p']).strip().splitlines()
    if not z or z[-1].split('-> ')[-1].strip() != '0':
        return 'FAIL', 'hostgiac -p: %s gives %s' % (expr, z[-1:])
    return 'PASS', ''


def main():
    a = sys.argv[1:]
    jobs = 6
    if '-j' in a:
        i = a.index('-j')
        jobs = int(a[i + 1])
        del a[i:i + 2]
    binary, corpus = a[:2]
    lines = [l.rstrip('\n') for l in open(corpus, encoding='utf-8') if l.strip() and not l.startswith('#')]
    with ThreadPoolExecutor(jobs) as ex:
        res = list(ex.map(lambda l: check(binary, l), lines))
    bad = 0
    for l, (v, why) in zip(lines, res):
        if v != 'PASS':
            bad += 1
            print('FAIL  %s  [%s]' % (l.split('  #')[0], why))
    print('%d problems: %d pass, %d fail' % (len(lines), len(lines) - bad, bad))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
