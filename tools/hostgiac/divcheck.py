#!/usr/bin/env python3
"""quo / rem / quorem steps checker (trinomial-audit task), independent of src/steps.cc.
usage: divcheck.py <binary> <corpus> [-j N] [--method M]      check every problem (one per line, # comments)
       divcheck.py --gen SEED                                  print a seeded corpus of generated problems
Each problem runs as `<binary> -S -e "<problem>"` (STEPS_METHOD=M: 0 long division, 1 synthetic division when offered).
Checks, for a problem that has steps: every "A=B" (also "A=B,C=D") of a math line is true at x = 31/7, -53/11, 101/13, 29/3 with exact
fractions (table lines of the synthetic division are skipped, their arithmetic lines are checked); the last step is
the division's check line (the answer box after it shows the console's text); the quotient
and remainder computed here by exact polynomial division are the answer's (quo, rem, quorem). A problem marked
"# nosteps" (after the problem, two spaces) must have none; one without the mark must have steps. Exit 1 on any FAIL."""
import random, re, subprocess, sys, os
from fractions import Fraction as F
from concurrent.futures import ThreadPoolExecutor

PTS = [F(31, 7), F(-53, 11), F(101, 13), F(29, 3)]

def ev(txt, x, v='x'):
    t = txt.strip().replace('^', '**')
    t = re.sub(r'(?<![\w.])(\d+)(?![\w.])', r'F(\1)', t)
    t = re.sub(r'(?<![\w.])%s(?![\w(])' % v, 'X', t)
    return eval(t, {'__builtins__': {}}, {'F': F, 'X': F(x)})

def poly_of(txt, v='x'):
    """[(coefficients low to high)] of a polynomial text in x (interpolated from its values, degree < 14)"""
    xs = list(range(0, 14))
    ys = [ev(txt, x, v) for x in xs]
    # Newton -> monomial coefficients through Lagrange with exact fractions
    n = len(xs)
    coef = [F(0)] * n
    for i in range(n):
        num = [F(1)]
        den = F(1)
        for j in range(n):
            if j == i:
                continue
            num = [F(0)] + num
            for k in range(len(num) - 1):
                num[k] -= xs[j] * num[k + 1]
            den *= xs[i] - xs[j]
        for k in range(len(num)):
            coef[k] += ys[i] * num[k] / den
    while coef and coef[-1] == 0:
        coef.pop()
    return coef

def divide(n, d):
    n = list(n)
    q = [F(0)] * max(len(n) - len(d) + 1, 1)
    while len(n) >= len(d) and n:
        c = n[-1] / d[-1]
        k = len(n) - len(d)
        q[k] = c
        for i in range(len(d)):
            n[k + i] -= c * d[i]
        while n and n[-1] == 0:
            n.pop()
    return q, n

def args_of(prob):
    m = re.fullmatch(r'(quo|rem|quorem)\((.*)\)', prob)
    cmd, inner = m.group(1), m.group(2)
    depth, parts, cur = 0, [], ''
    for ch in inner:
        if ch == '(':
            depth += 1
        elif ch == ')':
            depth -= 1
        if ch == ',' and depth == 0:
            parts.append(cur); cur = ''
        else:
            cur += ch
    parts.append(cur)
    return cmd, parts

def prep(t):  # TI typing: 5x -> 5*x
    return re.sub(r'(\d)([a-z(])', r'\1*\2', re.sub(r'\)\(', ')*(', t))

def run(binary, prob, method):
    env = dict(os.environ)
    env['STEPS_METHOD'] = str(method)
    try:
        return subprocess.run([binary, '-S', '-e', prob], capture_output=True, text=True, timeout=60, errors='replace', env=env).stdout
    except subprocess.TimeoutExpired:
        return 'TIMEOUT'

def norm(t):
    return re.sub(r'\s+', '', t).split('~')[0]

def check(binary, line, method):
    prob = line.split('  #')[0].strip()
    vm = re.search(r'(?<![\w])([a-z])(?![\w(])', prob.split('(', 1)[1])
    v = vm.group(1) if vm else 'x'
    nostep = '# nosteps' in line
    out = run(binary, prob, method).splitlines()
    head = out[0] if out else ''
    steps = '[ok,' in head
    if nostep:
        return ('PASS', '') if not steps else ('FAIL', 'has steps, expected none')
    if not steps:
        return 'FAIL', 'no steps'
    ans = [l for l in out if l.startswith('   FlowCE answer:')]
    body = [l for l in out[1:] if not l.startswith('   ') and (l.startswith('  '))]
    body = [l for l in body if not l.startswith('[') and not l.startswith(' [')]
    if not ans or not body:
        return 'FAIL', 'no answer or no lines'
    if not body[-1].lstrip().startswith('Check: divisor times quotient'):  # (then the answer box: the console's text)
        return 'FAIL', 'the last step is not the division check'
    for l in body:
        m = l.split(':  ', 1)
        math = m[1] if len(m) == 2 else l.strip().lstrip('= ')
        if math.startswith('[') or '[[' in math or 'undef' in math:
            continue
        if l.lstrip().startswith('Write c'):  # (the synthetic setup: 3x+1=0,x=-1/3 is a condition, not an identity)
            continue
        # a line "A=B" or "A=B,C=D": each equality at the test points
        for eq in re.split(r',(?=\s*[-(\dx])', math):
            sides = eq.split('=')
            if len(sides) < 2 or any(not s.strip() for s in sides):
                continue
            if re.search(r'[a-z]', re.sub(r'%s' % v, '', ''.join(sides))) and not re.search(r'\bx\b', ''.join(sides)):
                continue
            for x in PTS:
                try:
                    vals = [ev(s, x, v) for s in sides]
                except Exception as e:
                    return 'FAIL', 'cannot read %r (%s)' % (eq, e)
                if any(v != vals[0] for v in vals):
                    return 'FAIL', 'false line: %s at x=%s' % (eq.strip(), x)
    # the quotient and remainder, independently
    cmd, parts = args_of(prob)
    n = poly_of(prep(parts[0]), v); d = poly_of(prep(parts[1]), v)
    q, r = divide(n, d)
    def val(c, x): return sum(ci * F(x) ** i for i, ci in enumerate(c))
    cons = ans[0].split(':', 1)[1].split('~')[0].strip()
    pieces = [cons] if cmd != 'quorem' else re.fullmatch(r'\[(.*),(.*)\]', cons).groups()
    want = [q, r] if cmd == 'quorem' else [q] if cmd == 'quo' else [r]
    for pc, w in zip(pieces, want):
        for x in PTS:
            if ev(prep(pc.replace(' ', '')), x, v) != val(w, x):
                return 'FAIL', 'answer %s is not the %s computed here' % (pc, cmd)
    return 'PASS', ''

def gen(seed):
    R = random.Random(seed)
    out = ['# quo/rem/quorem problems: python -I tools/hostgiac/divcheck.py --gen %d  (plus the hand-written block above it)' % seed]
    def poly(cs, v='x'):
        s = ''
        for k in range(len(cs) - 1, -1, -1):
            c = cs[k]
            if c == 0:
                continue
            m = '' if k == 0 else v if k == 1 else '%s^%d' % (v, k)
            if m and abs(c) == 1:
                t = ('-' if c < 0 else '') + m
            else:
                t = str(c) + m
            s += ('+' if c > 0 and s else '') + t
        return s or '0'
    cmds = ['quo', 'rem', 'quorem']
    for i in range(60):
        dn = R.randint(2, 5)
        kind = i % 4
        if kind == 0:   # x - c
            dd = [1, R.choice([c for c in range(-6, 7) if c])]
            d = [-dd[1], 1]
        elif kind == 1:  # a x + b
            a = R.choice([2, 3, 4, 5]); b = R.choice([c for c in range(-7, 8) if c]); d = [b, a]
        elif kind == 2:  # quadratic divisor
            d = [R.randint(-5, 5), R.randint(-4, 4), R.choice([1, 1, 2, 3, -1])]
        else:            # x^k +- c
            k = R.choice([2, 3])
            d = [R.choice([-8, -4, -1, 1, 3])] + [0] * (k - 1) + [1]
        if d[-1] == 0:
            d[-1] = 1
        dn = max(dn, len(d))
        n = [R.randint(-9, 9) for _ in range(dn + 1)]
        if n[-1] == 0:
            n[-1] = R.choice([1, 2, -1, 3])
        v = 'x'
        out.append('%s(%s,%s)' % (cmds[i % 3], poly(n, v), poly(d, v)))
    return '\n'.join(out)

def main():
    a = sys.argv[1:]
    if a and a[0] == '--gen':
        print(gen(int(a[1]))); return
    jobs, method = 6, 0
    if '-j' in a:
        i = a.index('-j'); jobs = int(a[i + 1]); del a[i:i + 2]
    if '--method' in a:
        i = a.index('--method'); method = int(a[i + 1]); del a[i:i + 2]
    binary, corpus = a[:2]
    lines = [l.rstrip('\n') for l in open(corpus, encoding='utf-8') if l.strip() and not l.startswith('#')]
    with ThreadPoolExecutor(jobs) as ex:
        res = list(ex.map(lambda l: check(binary, l, method), lines))
    bad = 0
    for l, (v, why) in zip(lines, res):
        if v != 'PASS':
            bad += 1
            print('FAIL  %s  [%s]' % (l.split('  #')[0], why))
    print('%d problems: %d pass, %d fail' % (len(lines), len(lines) - bad, bad))
    sys.exit(1 if bad else 0)

if __name__ == '__main__':
    main()
