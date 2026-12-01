#!/usr/bin/env python3
"""Independent check of the canonical_form steps (vertex form, a, transformations from y=x^2).
usage: vertexcheck.py <hostgiac binary> <corpus file>
For every canonical_form(P) problem: a, b, c of P are read through `hostgiac -p` (coeff), and the
vertex (-b/2a, f(-b/2a)), h and k are computed here in exact fractions. Then the steps (-S) must
show: the vertex line equal to (-b/2a, f(-b/2a)); the line before it (and the console's answer, -k -p)
expanding back to P (normal(difference)=0 through `hostgiac -p`); "The value of a" equal to a; and
exactly the transformations that follow from the sign and size of h, k, a (nothing for one that does
not apply): Vertical stretch |a| (|a|>1), Vertical compression |a| (0<|a|<1), Opens up (a>0) or
Reflect over the x-axis (a<0), Shift left/right |h|, Shift up/down |k|, in that order. A problem
without steps must be one the engine does not complete (no x term: b=0, not a quadratic, two
variables). Prints "N problems: M checked, K without steps (expected), F failures"."""
import re, subprocess, sys
from fractions import Fraction

BIN = sys.argv[1]


def hg(args):
    r = subprocess.run([BIN] + args, capture_output=True, timeout=60)
    return r.stdout.decode('utf-8', 'replace').replace('\r', '')


def plain(e):
    return hg(['-p', '-e', e]).strip().split(' -> ')[-1]


def frac(s):
    s = s.strip().replace(' ', '')
    if s.startswith('(') and s.endswith(')'):
        s = s[1:-1]
    return Fraction(s)


def steps(prob):
    out = hg(['-S', '-e', prob]).split('\n')
    head = out[0]
    st = []
    for l in out[1:]:
        m = re.match(r'^  (.+?):  (.*)$', l)
        if m:
            st.append((m.group(1), m.group(2)))
    return head, st


def main():
    probs = [l.strip() for l in open(sys.argv[2], encoding='utf-8') if l.strip() and not l.startswith('#')]
    checked = nosteps = fails = 0
    for prob in probs:
        P = re.sub(r'(\d|\))(?=[a-z(])', lambda m: m.group(1) + '*', prob[len('canonical_form('):-1])  # (2x typed is 2*x: -p has no implicit product)
        head, st = steps(prob)
        bad = []
        if '[ok' not in head:
            # expected only when there is nothing to complete: no x term, not a quadratic, two variables
            co = [plain('coeff(normal(%s),x,%d)' % (P, i)) for i in (2, 1, 0)]
            if re.search(r'[yz]', P) or co[0] in ('0', '') or co[1] == '0' or '#' in ''.join(co) or not all(re.fullmatch(r'-?[\d/().]+', c) for c in co):
                nosteps += 1
                continue
            bad.append('no steps for a quadratic with an x term')
        else:
            try:
                a, b, c = [frac(plain('coeff(normal(%s),x,%d)' % (P, i))) for i in (2, 1, 0)]
            except ValueError:
                print('FAIL %s: steps for an input that is not a rational quadratic in x' % prob)
                fails += 1
                continue
            h = -b / (2 * a)
            k = a * h * h + b * h + c
            titles = [t for t, _ in st]
            def line(t):
                return [v for tt, v in st if tt == t]
            # the vertex
            vx = line('The vertex')
            if len(vx) != 1 or not (vx[0].startswith('((') and vx[0].endswith('))')) or [frac(t) for t in vx[0].strip('()').split(',')] != [h, k]:  # (restore: ((h,k)): the page drops one pair, the point keeps the other)
                bad.append('vertex %r, expected (%s,%s)' % (vx, h, k))
            # vertex form expands back to the input: the line before the vertex, and the console's answer
            vi = titles.index('The vertex') if 'The vertex' in titles else -1
            forms = [st[vi - 1][1]] if vi > 0 else []
            forms.append(hg(['-k', '-p', '-e', prob]).strip().split(' -> ')[-1])
            for f in forms:
                if plain('normal(expand(%s)-(%s))' % (f, P)) != '0':
                    bad.append('%s does not expand to %s' % (f, P))
            # the value of a and the transformations
            va = line('The value of a')
            if not (len(va) == 1 and va[0].startswith('a=') and frac(va[0][2:]) == a):
                bad.append('value of a %r, expected %s' % (va, a))
            exp = []
            if abs(a) > 1: exp.append(('Vertical stretch', abs(a)))
            if 0 < abs(a) < 1: exp.append(('Vertical compression', abs(a)))
            exp.append(('Reflect over the x-axis: opens down', None) if a < 0 else ('Opens up', None))
            if True:
                if h > 0: exp.append(('Shift right', h))  # the vertex is at x=h
                if h < 0: exp.append(('Shift left', -h))
            if k > 0: exp.append(('Shift up', k))
            if k < 0: exp.append(('Shift down', -k))
            got = []
            tr = ('Vertical stretch', 'Vertical compression', 'Opens up', 'Reflect over the x-axis: opens down', 'Shift left', 'Shift right', 'Shift up', 'Shift down')
            for t, v in st[vi + 2:]:
                got.append((t, v))
            if [t for t, _ in got] != [t for t, _ in exp]:
                bad.append('transformations %s, expected %s' % ([t for t, _ in got], [t for t, _ in exp]))
            else:
                for (t, v), (t2, amt) in zip(got, exp):
                    if amt is not None and frac(v) != amt:
                        bad.append('%s amount %s, expected %s' % (t, v, amt))
            # nothing besides the transformations after the vertex; the last of the old steps is the vertex
            if any(t in tr or t == 'The value of a' for t in titles[:vi]):
                bad.append('transformation before the vertex')
            checked += 1
        if bad:
            fails += 1
            print('FAIL %s: %s' % (prob, '; '.join(bad)))
    print('%d problems: %d checked, %d without steps (expected), %d failures' % (len(probs), checked, nosteps, fails))
    return 1 if fails else 0


sys.exit(main())
