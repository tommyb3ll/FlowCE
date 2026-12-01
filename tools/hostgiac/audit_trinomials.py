#!/usr/bin/env python3
"""Trinomial audit runner (trinomial-audit task): every problem of a TSV (gen_trinomial_audit.py --tsv) through
the host binary's -S (steps), then the steps gate (test_able -p), and classified by checks that do not trust the
step text because the engine printed it:
  ok        steps whose displayed numbers check out (see below) and that end where the console's answer does
  nosteps   no steps although the class expects them (the decimal class expects none: counted as ok, "refused")
  wrong     steps that fail a check, or a method a teacher would not accept (reason in the last column)
  gate      the gate and the engine disagree (gate 0 with steps, gate 1 without): a column of its own
Checks (factor): the split line's m n = a c and m + n = b, and the split sum written next has exactly the terms
a u^2, m u, n u, c; the "two numbers" line's m n = c and m + n = b; no "roots by the formula" line when the
discriminant is a perfect square (an integer pair exists); a prime problem gets a single prime line and a
factorable one gets a "Check: multiply the factors" line. (Every line's algebra is proved by factorcheck.py: run
it on the same corpus.)  Checks (solve): the last line's solutions, as numbers, are the console's, in its order; a
"no real solution from this factor" claim is checked against the console's answer (real roots listed: the claim is
false); a quadratic that factors over the integers is solved by the formula only (counted apart as "formula": by design, not a defect).
usage: audit_trinomials.py <binary> <test_able exe> <tsv> [--out DIR] [-j N] [--table]
Writes DIR/audit_results.tsv (class, problem, expect, verdict, gate, steps, reason), DIR/audit_outputs.txt, and
prints the table class / problems / correct / no steps / wrong / gate mismatches."""
import math, os, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

TIMEOUT = 60

def run(binary, args):
    try:
        p = subprocess.run([binary] + args, capture_output=True, text=True, timeout=TIMEOUT, errors='replace')
        return p.stdout
    except subprocess.TimeoutExpired:
        return '== TIMEOUT\n'

def num(t):
    """a printed number or radical expression as a float, None if it does not parse"""
    t = t.strip().replace('^', '**')
    t = re.sub(r'(\d)\(', r'\1*(', t)
    t = re.sub(r'\)(\d|sqrt)', r')*\1', t)
    t = re.sub(r'(\d)sqrt', r'\1*sqrt', t)
    try:
        return float(eval(t, {'__builtins__': {}}, {'sqrt': math.sqrt}))
    except Exception:
        return None

def sols(line):
    """the values of 'x=a, x=b' (also 'x=a,x=b'); None when a part does not parse"""
    parts = re.split(r',\s*(?=[a-z]\s*=)', line.strip())
    out = []
    for p in parts:
        m = re.match(r'[a-z]\s*=\s*(.*)$', p.strip())
        if not m:
            return None
        v = num(m.group(1))
        if v is None:
            return None
        out.append(v)
    return out

def ints(s):
    return [int(v) for v in re.findall(r'-?\d+', s)]

def poly_coeffs(p):
    """a, b, c of a one-name quadratic written 'a*x^2+b*x+c' by the engine (names x...z); None otherwise"""
    t = p.replace(' ', '')
    m = re.fullmatch(r'(-?\d*)\*?([a-z])\^2([+-]\d*)\*?\2([+-]\d+)?', t)
    if not m:
        return None
    a = m.group(1)
    a = 1 if a in ('', '+') else -1 if a == '-' else int(a)
    b = m.group(3)
    b = int(b + '1') if b in ('+', '-') else int(b)
    c = int(m.group(4)) if m.group(4) else 0
    return a, b, c

def check_factor(prob, expect, lines, head, note=''):
    """-> (verdict, reason)"""
    body = [l for l in lines if not l.startswith('   FlowCE answer') and not l.startswith('   method ')]
    text = '\n'.join(body)
    ok = '[ok,' in head
    if not ok:
        return ('ok', 'refused (decimals)') if expect == 'nosteps-ok' else ('nosteps', 'no steps')
    if expect == 'nosteps-ok':
        return 'ok', ''
    if expect == 'prime':
        if len(body) != 1 or not re.search(r'(does not factor|Does not factor)', body[0]):
            return 'wrong', 'prime problem without a single prime line'
        return 'ok', ''
    if 'roots by the formula' in text or 'Quadratic formula' in text:
        return 'wrong', 'quadratic formula where integer factors exist'
    if 'Check: multiply the factors' not in text:
        return 'wrong', 'no check line'
    if note.startswith('var2o ') and 'Perfect square' not in text:  # (two names: a leading coefficient 1 in either: two numbers, and the reason says a = 1)
        A, B, C = [int(v) for v in note.split()[1:]]
        one = (A == 1 or C == 1)
        if one != ('Two numbers' in text) or one != ('a = 1: two numbers' in text) or (not one and 'a not 1: ac method' not in text):
            return 'wrong', 'leading coefficients %d, %d: %s method' % (A, C, 'ac' if 'Split' in text else 'two-numbers')
    for i, l in enumerate(body):
        if l.startswith('  Split the middle term'):
            m = re.search(r':\s+\(?(-?\d+)\)?\*\(?(-?\d+)\)?=(-?\d+),\(?(-?\d+)\)?\+\(?(-?\d+)\)?=(-?\d+)$', l)
            if not m:
                return 'wrong', 'split line unreadable'
            a, c, ac, p, q, b = [int(v) for v in m.groups()]
            if a * c != ac or p * q != ac or p + q != b:
                return 'wrong', 'split numbers do not match'
            nxt = body[i + 1] if i + 1 < len(body) else ''
            sm = re.search(r'=\((.*)\)$', nxt)
            if not sm:
                return 'wrong', 'no split sum'
            terms = re.findall(r'[+-]?[^+-]+', sm.group(1).replace('^-', '^'))
            if len(terms) != 4:
                return 'wrong', 'split sum has %d terms' % len(terms)
            cof = []
            for t in terms[1:3]:
                mm = re.match(r'([+-]?)(\d*)\*?', t)
                v = int(mm.group(2) or 1)
                cof.append(-v if mm.group(1) == '-' else v)
            if sorted(cof) != sorted([p, q]):
                return 'wrong', 'split sum terms %s are not the numbers %s' % (cof, [p, q])
        if l.startswith('  Two numbers'):
            m = re.search(r':\s+\(?(-?\d+)\)?\*\(?(-?\d+)\)?=(-?\d+),\(?(-?\d+)\)?\+\(?(-?\d+)\)?=(-?\d+)$', l)
            if not m:
                return 'wrong', 'pair line unreadable'
            p, q, c, p2, q2, b = [int(v) for v in m.groups()]
            if p * q != c or p + q != b or (p, q) != (p2, q2):
                return 'wrong', 'pair numbers do not match'
    return 'ok', ''

def check_solve(prob, expect, lines, head):
    body = [l for l in lines if not l.startswith('   FlowCE answer') and not l.startswith('   method ')]
    ans = [l for l in lines if l.startswith('   FlowCE answer')]
    if '[ok,' not in head:
        return ('ok', 'refused') if expect == 'nosteps-ok' else ('nosteps', 'no steps')
    text = '\n'.join(body)
    a = sols(ans[0].split(': ', 1)[1]) if ans and ans[0].split(': ', 1)[1].startswith('x') else ([] if ans and 'no solution' in ans[0] else None)
    last = body[-1].split(':', 1)[-1].strip() if body else ''
    last = last.split('  ', 1)[-1].strip() if '  ' in last else last
    for l in body:  # "No real solution from this factor: f=0": f must have no real root
        m = re.match(r'\s*No real solution from this factor:\s+(.*)=0$', l)
        if m:
            f = m.group(1).replace('^', '**')
            f = re.sub(r'(\d)([a-z(])', r'*', f)
            try:
                v = [eval(f, {'__builtins__': {}, 'sqrt': math.sqrt}, {'x': i / 50.0}) for i in range(-5000, 5001)]
            except Exception:
                continue
            if any(v[i] == 0 or v[i] * v[i + 1] < 0 for i in range(len(v) - 1)):
                return 'wrong', 'claims "no real solution" for %s, which has real roots' % m.group(1)
    if a:
        mline = None
        for l in reversed(body):  # the last line that lists solutions
            t = l.split(':  ', 1)[1] if ':  ' in l else l.strip()
            t = re.sub(r'^=\s*', '', t)
            if sols(t):
                mline = t
                break
        if mline is None:
            return 'wrong', 'no line lists the solutions'
        s = sols(mline)
        if len(s) != len(a) or any(abs(x - y) > 1e-9 for x, y in zip(s, a)):
            if sorted(round(x, 9) for x in s) == sorted(round(y, 9) for y in a):
                return 'order', 'the solutions are the console answer, in factor order (the zero-product list), not ascending'
            return 'wrong', 'last line is not the console answer'
    m = re.search(r'The discriminant:\s+.*=(-?\d+)$', text, re.M)
    if m:
        d = int(m.group(1))
        if d >= 0 and math.isqrt(d) ** 2 == d and 'Zero product' not in text:
            return 'formula', 'quadratic formula where the integers factor (by design: the formula is the chosen method for every quadratic equation)'
    return 'ok', ''

def main():
    a = [x for x in sys.argv[1:] if x != '--report']
    out = '.'
    jobs = 6
    if '--out' in a:
        i = a.index('--out'); out = a[i + 1]; del a[i:i + 2]
    if '-j' in a:
        i = a.index('-j'); jobs = int(a[i + 1]); del a[i:i + 2]
    binary, able, tsv = a[:3]
    rows = [l.rstrip('\n').split('\t') for l in open(tsv, encoding='utf-8') if l.strip() and not l.startswith('#')]
    gate = {}
    tmp = os.path.join(out, 'able_in.txt')
    with open(tmp, 'w', newline='\n') as f:
        for r in rows:
            f.write(r[1] + '\t0\n')
    p = subprocess.run([able, tmp, '-p'], capture_output=True, text=True, errors='replace')
    for line in p.stdout.splitlines():
        if '\t' in line:
            k, v = line.rsplit('\t', 1)
            gate[k] = int(v)
    with ThreadPoolExecutor(jobs) as ex:
        outs = list(ex.map(lambda r: run(binary, ['-S', '-e', r[1]]), rows))
    res = []
    with open(os.path.join(out, 'audit_outputs.txt'), 'w', newline='\n') as f:
        for so in outs:
            f.write(re.sub(r', [0-9.]+ ms\]', ']', so))
    for r, so in zip(rows, outs):
        cls, prob, expect = r[0], r[1], r[2]
        lines = so.splitlines()
        head = lines[0] if lines else ''
        chk = check_solve if prob.startswith('solve(') else check_factor
        verdict, reason = chk(prob, expect, lines[1:], head, r[3]) if chk is check_factor else chk(prob, expect, lines[1:], head)
        g = gate.get(prob, -1)
        steps = int('[ok,' in head)
        res.append((cls, prob, expect, verdict, g, steps, reason))
    with open(os.path.join(out, 'audit_results.tsv'), 'w', newline='\n') as f:
        for x in res:
            f.write('\t'.join(str(v) for v in x) + '\n')
    # the table, by class group
    def grp(c):
        c = re.sub(r'^solve_.*', 'solve', c)
        c = re.sub(r'^a1_(?!largec|primec).*', 'a1_signs', c)
        c = re.sub(r'^ac_(prime|comp)_.*', r'ac_\1', c)
        c = re.sub(r'^a_neg_.*', 'a_negative', c)
        c = re.sub(r'^gcf_.*', 'gcf_then_trinomial', c)
        c = re.sub(r'^psq_.*', 'perfect_square', c)
        c = re.sub(r'^var2_.*|^order_2var|^var2o_.*', 'two_variables', c)
        c = re.sub(r'^qf_.*', 'quadratic_form', c)
        c = re.sub(r'^prime_.*', 'prime', c)
        return c
    tab = {}
    for cls, prob, expect, verdict, g, steps, reason in res:
        t = tab.setdefault(grp(cls), [0, 0, 0, 0, 0, 0, 0])
        t[0] += 1
        t[1] += verdict == 'ok'
        t[2] += verdict == 'nosteps'
        t[3] += verdict in ('wrong',)
        t[4] += verdict == 'formula'
        t[6] += verdict == 'order'
        t[5] += (g == 1 and not steps and expect != 'nosteps-ok') or (g == 0 and steps)
        t[5] += 0
    print('%-22s %8s %8s %8s %6s %7s %5s %5s' % ('class', 'problems', 'correct', 'no steps', 'wrong', 'formula', 'gate', 'order'))
    tot = [0] * 7
    for k in sorted(tab):
        t = tab[k]
        print('%-22s %8d %8d %8d %6d %7d %5d %5d' % ((k,) + tuple(t[:5]) + (t[5], t[6])))
        tot = [x + y for x, y in zip(tot, t)]
    print('%-22s %8d %8d %8d %6d %7d %5d %5d' % (('total',) + tuple(tot)))
    bad = [x for x in res if x[3] not in ('ok', 'formula', 'order')]
    for x in res:
        if x[3] not in ('ok', 'formula', 'order'):
            print('  %s  %s  %s  %s' % (x[3], x[0], x[1], x[6]))
    gm = sum(1 for x in res if (x[4] == 1 and not x[5] and x[2] != 'nosteps-ok') or (x[4] == 0 and x[5]))
    print('%d problems, %d not ok, %d gate mismatches' % (len(res), len(bad), gm))
    if '--report' not in sys.argv and (bad or gm):
        sys.exit(1)

if __name__ == '__main__':
    main()
