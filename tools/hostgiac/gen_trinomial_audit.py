#!/usr/bin/env python3
"""Trinomial audit corpus (trinomial-audit task): factoring problems of every kind an Algebra 2 class asks for,
seeded and reproducible, built from chosen factors so the right answer is known before any engine runs.
usage: python -I gen_trinomial_audit.py [--seed N] [--tsv FILE] [--corpus FILE] [--exclude FILE ...]
  --tsv     class<TAB>problem<TAB>expect<TAB>note   (problem: the text typed in the console, factor(...) or solve(...))
  --corpus  the factor(...) lines only, in the format tools/hostgiac/factorcheck.py reads ("# expect: steps|prime|nosteps-ok")
  --exclude files whose problems are never produced again (existing corpora: factor(...) lines compared with spaces
            and '*' removed; golden .in files work too)
Deterministic per seed; no duplicates; problems already in the excluded files are skipped."""
import argparse
import math
import random
import re
import sys
from math import gcd, isqrt
from fractions import Fraction

def norm(s):
    return re.sub(r'\s+|\*', '', s.split('#')[0])

def term(c, mono, first):
    """coefficient c (int or str like '1/2') times mono ('x^2', 'x*y', ''): '+5x', '-x^2', '3'"""
    if isinstance(c, str):
        s = c
        neg = s.startswith('-')
        body = s[1:] if neg else s
        txt = body + mono
    else:
        neg = c < 0
        a = abs(c)
        if mono == '':
            txt = str(a)
        else:
            txt = mono if a == 1 else str(a) + mono
            if a != 1 and mono[0].isdigit():
                txt = str(a) + '*' + mono
    return ('-' if neg else ('' if first else '+')) + txt

def poly(terms):
    """terms: [(coef, mono)] in typed order; zero coefficients skipped"""
    out = ''
    for c, m in terms:
        if c == 0:
            continue
        out += term(c, m, out == '')
    return out

def xy(m, v1, v2=None):
    return m

class G:
    def __init__(self, seed, excl):
        self.r = random.Random(seed)
        self.rows = []
        self.seen = set(excl)

    def add(self, cls, prob, expect='steps', note=''):
        k = norm(prob)
        if k in self.seen:
            return False
        self.seen.add(k)
        self.rows.append((cls, prob, expect, note))
        return True

    def fac(self, cls, expr, expect='steps', note=''):
        return self.add(cls, 'factor(%s)' % expr, expect, note)

    def many(self, cls, n, make, tries=2000):
        got = 0
        for _ in range(tries):
            if got >= n:
                break
            if make():
                got += 1
        return got

def build(seed, excl):
    g = G(seed, excl)
    R = g.r
    X = 'x'

    def nz(lo, hi):
        while True:
            v = R.randint(lo, hi)
            if v:
                return v

    # ---- a = 1: every sign pattern of b and c. x^2+bx+c = (x+m)(x+n)
    for name, sm, sn in (('a1_++', 1, 1), ('a1_-+', -1, -1), ('a1_+-', 1, -1), ('a1_--', 1, -1)):
        def mk(name=name, sm=sm, sn=sn):
            m, n = R.randint(1, 12), R.randint(1, 12)
            if name == 'a1_--':
                m, n = max(m, n), min(m, n)
                if m == n:
                    return False
                m, n = -m, n  # larger magnitude negative: b negative, c negative
            elif name == 'a1_+-':
                if m == n:
                    return False
                m, n = max(m, n), -min(m, n)  # larger magnitude positive: b positive, c negative
            else:
                m, n = sm * m, sn * n
            return g.fac(name, poly([(1, X + '^2'), (m + n, X), (m * n, '')]), 'steps', '(x%+d)(x%+d)' % (m, n))
        g.many(name, 12, mk)
    # large c with many factor pairs, c prime
    def mk_large():
        c = R.choice([360, 720, 144, 240, 180, 420, 540, 120, 96, 288, 504, 600, 900, 840])
        ds = [d for d in range(1, c + 1) if c % d == 0 and d * d <= c]
        d = R.choice(ds)
        m, n = d, c // d
        sg = R.choice([(1, 1), (-1, -1), (1, -1), (-1, 1)])
        if sg[0] * sg[1] > 0:
            m, n = sg[0] * m, sg[1] * n
            cc = m * n
        else:
            m, n = m, -n
            cc = m * n
        return g.fac('a1_largec', poly([(1, X + '^2'), (m + n, X), (cc, '')]), 'steps', '(x%+d)(x%+d)' % (m, n))
    g.many('a1_largec', 14, mk_large)
    primes = [2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37]
    def mk_primec():
        p = R.choice(primes)
        one = R.choice([1, -1])
        # c = +-p: (x+1)(x+p), (x-1)(x-p), (x+1)(x-p), (x-1)(x+p)
        m, n = R.choice([(1, p), (-1, -p), (1, -p), (-1, p)])
        return g.fac('a1_primec', poly([(1, X + '^2'), (m + n, X), (m * n, '')]), 'steps', '(x%+d)(x%+d)' % (m, n))
    g.many('a1_primec', 12, mk_primec)

    # ---- a > 1: (px+q)(rx+s)
    def acmake(name, alist, signs, n, mult_gcd=False):
        def mk():
            a = R.choice(alist)
            ps = [(p, a // p) for p in range(1, a + 1) if a % p == 0]
            p, r = R.choice(ps)
            q, s = R.randint(1, 9) * R.choice(signs), R.randint(1, 9) * R.choice(signs)
            b = p * s + q * r
            c = q * s
            A = p * r
            if gcd(gcd(A, abs(b)), abs(c)) != 1:
                return False
            if b == 0:
                return False
            return g.fac(name, poly([(A, X + '^2'), (b, X), (c, '')]), 'steps', '(%sx%+d)(%sx%+d)' % (p, q, r, s))
        g.many(name, n, mk)
    acmake('ac_prime_++', [2, 3, 5, 7], [1], 7)
    acmake('ac_prime_-+', [2, 3, 5, 7], [-1], 7)
    acmake('ac_prime_mixed', [2, 3, 5, 7], [1, -1], 14)
    acmake('ac_comp_++', [4, 6, 8, 9, 10, 12], [1], 7)
    acmake('ac_comp_-+', [4, 6, 8, 9, 10, 12], [-1], 7)
    acmake('ac_comp_mixed', [4, 6, 8, 9, 10, 12, 15, 16], [1, -1], 16)
    # a < 0 and a = -1
    def mk_neg(name, alist):
        def mk():
            a = R.choice(alist)
            m, n = nz(-9, 9), nz(-9, 9)
            if a == 1:
                b, c = m + n, m * n
                A = 1
            else:
                ps = [(p, a // p) for p in range(1, a + 1) if a % p == 0]
                p, r = R.choice(ps)
                q, s = nz(-9, 9), nz(-9, 9)
                A, b, c = p * r, p * s + q * r, q * s
            if b == 0 or gcd(gcd(A, abs(b)), abs(c)) != 1:
                return False
            return g.fac(name, poly([(-A, X + '^2'), (-b, X), (-c, '')]), 'steps', '-(...)')
        return mk
    g.many('a_neg_-1', 12, mk_neg('a_neg_-1', [1]))
    g.many('a_neg_-a', 18, mk_neg('a_neg_-a', [2, 3, 4, 5, 6, 8, 9, 10, 12]))

    # ---- GCF first, then a trinomial
    def gcf_make(name, n, kind):
        def mk():
            k = R.choice([2, 3, 4, 5, 6, 7, 8, 9, 10, 12]) if kind in ('num', 'both', 'neg') else 1
            e = R.choice([1, 1, 2]) if kind in ('pow', 'both') else 0
            if R.random() < 0.5:
                m, n2 = nz(-8, 8), nz(-8, 8)
                A, b, c = 1, m + n2, m * n2
            else:
                a = R.choice([2, 3, 5, 6])
                ps = [(p, a // p) for p in range(1, a + 1) if a % p == 0]
                p, r = R.choice(ps)
                q, s = nz(-7, 7), nz(-7, 7)
                A, b, c = p * r, p * s + q * r, q * s
            if gcd(gcd(A, abs(b)), abs(c)) != 1 or b == 0:
                return False
            sg = -1 if kind == 'neg' else 1
            if kind == 'neg' and R.random() < 0.5:
                k = 1
            k *= sg
            if kind == 'pow' and R.random() < 0.3:
                k = -1
            T = [(k * A, X + '^%d' % (2 + e) if 2 + e > 1 else X), (k * b, X + '^%d' % (1 + e) if 1 + e > 1 else X), (k * c, X + '^%d' % e if e > 1 else (X if e == 1 else ''))]
            return g.fac(name, poly(T), 'steps', 'gcf %d x^%d' % (k, e))
        g.many(name, n, mk)
    gcf_make('gcf_number', 10, 'num')
    gcf_make('gcf_power', 10, 'pow')
    gcf_make('gcf_both', 10, 'both')
    gcf_make('gcf_negative', 10, 'neg')

    # ---- perfect squares
    def psq(name, n, a_set, with_gcf):
        def mk():
            a = R.choice(a_set)
            q = R.randint(1, 9) * R.choice([1, -1])
            k = R.choice([2, 3, 5]) if with_gcf else 1
            return g.fac(name, poly([(k * a * a, X + '^2'), (k * 2 * a * q, X), (k * q * q, '')]), 'steps', '%s(%dx%+d)^2' % ('%d*' % k if k > 1 else '', a, q))
        g.many(name, n, mk)
    psq('psq_a1', 8, [1], False)
    psq('psq_a>1', 10, [2, 3, 4, 5, 6, 7], False)
    psq('psq_gcf', 8, [1, 2, 3], True)

    # ---- two variables
    letters = [('x', 'y'), ('a', 'b'), ('m', 'n'), ('p', 'q'), ('r', 's'), ('u', 'v'), ('s', 't')]
    def two_var(name, n, kind):
        def mk():
            u, v = R.choice(letters)
            if kind == 'a1':
                m, n2 = nz(-9, 9), nz(-9, 9)
                A, b, c = 1, m + n2, m * n2
                k, pw = 1, ''
            elif kind == 'ac':
                a = R.choice([2, 3, 4, 5, 6])
                ps = [(p, a // p) for p in range(1, a + 1) if a % p == 0]
                p, r = R.choice(ps)
                q, s = nz(-7, 7), nz(-7, 7)
                A, b, c = p * r, p * s + q * r, q * s
                k, pw = 1, ''
            elif kind == 'gcf':
                m, n2 = nz(-6, 6), nz(-6, 6)
                A, b, c = 1, m + n2, m * n2
                k = R.choice([1, 2, 3, 5])
                pw = R.choice(['x', 'y', 'xy'])
            else:  # square
                a = R.choice([1, 2, 3, 4])
                q = R.randint(1, 6) * R.choice([1, -1])
                A, b, c = a * a, 2 * a * q, q * q
                k, pw = 1, ''
            if gcd(gcd(A, abs(b)), abs(c)) != 1 or b == 0:
                return False
            if kind == 'gcf':
                eu, ev = {'x': (1, 0), 'y': (0, 1), 'xy': (1, 1)}[pw]
                def mono(du, dv):
                    t = []
                    for nm, e in ((u, eu + du), (v, ev + dv)):
                        if e:
                            t.append(nm if e == 1 else '%s^%d' % (nm, e))
                    return '*'.join(t)
                T = [(k * A, mono(2, 0)), (k * b, mono(1, 1)), (k * c, mono(0, 2))]
                return g.fac(name, poly(T), 'steps', 'gcf')
            T = [(A, u + '^2'), (b, u + '*' + v), (c, v + '^2')]
            return g.fac(name, poly(T), 'steps', 'two vars')
        g.many(name, n, mk)
    two_var('var2_a1', 12, 'a1')
    two_var('var2_ac', 12, 'ac')
    two_var('var2_gcf', 10, 'gcf')
    two_var('var2_psq', 6, 'psq')
    # terms typed in another order
    def reorder(n):
        def mk():
            m, n2 = nz(-8, 8), nz(-8, 8)
            if R.random() < 0.5:
                A, b, c = 1, m + n2, m * n2
            else:
                a = R.choice([2, 3, 4, 6])
                ps = [(p, a // p) for p in range(1, a + 1) if a % p == 0]
                p, r = R.choice(ps)
                q, s = nz(-6, 6), nz(-6, 6)
                A, b, c = p * r, p * s + q * r, q * s
            if gcd(gcd(A, abs(b)), abs(c)) != 1 or b == 0:
                return False
            T = [(A, X + '^2'), (b, X), (c, '')]
            R.shuffle(T)
            if T[0][0] == 0:
                return False
            return g.fac('order', poly(T), 'steps', 'terms shuffled')
        g.many('order', n, mk)
    reorder(14)
    # two variables in another order
    def reorder2(n):
        def mk():
            m, n2 = nz(-7, 7), nz(-7, 7)
            A, b, c = 1, m + n2, m * n2
            if b == 0:
                return False
            T = [(A, 'x^2'), (b, 'x*y'), (c, 'y^2')]
            R.shuffle(T)
            return g.fac('order_2var', poly(T), 'steps', 'terms shuffled')
        g.many('order_2var', n, mk)
    reorder2(6)

    # ---- quadratic form
    def qf(name, n, k, alist, mode):
        def mk():
            a = R.choice(alist)
            ps = [(p, a // p) for p in range(1, a + 1) if a % p == 0]
            p, r = R.choice(ps)
            if mode == 'factorable':   # u = x^k, factors factor again: squares / cubes
                if k == 2:
                    m, n2 = R.choice([(-1, -4), (-4, -9), (1, 4), (-1, -9), (4, 9), (-1, 4), (1, -4), (-4, 1), (-9, 4), (-16, -1), (-4, -16), (-9, -25), (-1, -16)]) if a == 1 else (None, None)
                    if a == 1:
                        return g.fac(name, poly([(1, X + '^4'), (m + n2, X + '^2'), (m * n2, '')]), 'steps', 'refactors')
                    q, s = R.choice([(-1, 4), (-1, -4), (1, -4), (-4, -1), (1, 1)]), None
                    return False
                else:
                    m, n2 = R.choice([(1, -8), (-1, 8), (1, 8), (-1, -8), (8, 27), (-8, -27), (1, 27), (-1, -27), (-8, 1), (27, -8)])
                    return g.fac(name, poly([(1, X + '^6'), (m + n2, X + '^3'), (m * n2, '')]), 'steps', 'cubes')
            q, s = nz(-8, 8), nz(-8, 8)
            A, b, c = p * r, p * s + q * r, q * s
            if gcd(gcd(A, abs(b)), abs(c)) != 1 or b == 0:
                return False
            return g.fac(name, poly([(A, X + '^%d' % (2 * k)), (b, X + '^%d' % k), (c, '')]), 'steps', 'qform')
        g.many(name, n, mk)
    qf('qf_x4_a1', 12, 2, [1], 'plain')
    qf('qf_x4_ac', 10, 2, [2, 3, 4, 6], 'plain')
    qf('qf_x6_a1', 8, 3, [1], 'plain')
    qf('qf_x4_refactors', 10, 2, [1], 'factorable')
    qf('qf_x6_refactors', 8, 3, [1], 'factorable')
    # x^8, x^10 and an odd one
    for k, nm in ((4, 'qf_x8'), (5, 'qf_x10')):
        def mk(k=k, nm=nm):
            q, s = nz(-6, 6), nz(-6, 6)
            return g.fac(nm, poly([(1, X + '^%d' % (2 * k)), (q + s, X + '^%d' % k), (q * s, '')]), 'steps', 'qform')
        g.many(nm, 2, mk)

    # ---- fractions and decimals
    def frac_make(n):
        def mk():
            d = R.choice([2, 3, 4, 5, 6])
            m, n2 = nz(-6, 6), nz(-6, 6)
            A, b, c = 1, m + n2, m * n2
            if b == 0:
                return False
            if abs(b) % d == 0 and abs(c) % d == 0:
                return False
            def fr(v, mono):
                f = Fraction(v, d)
                if f == 0:
                    return ''
                sg = '-' if f < 0 else '+'
                f = abs(f)
                body = (mono if f.numerator == 1 else str(f.numerator) + mono) if mono else str(f.numerator)
                return sg + body + ('/%d' % f.denominator if f.denominator != 1 else '')
            s = (fr(1, X + '^2') + fr(b, X) + fr(c, '')).lstrip('+')
            return g.fac('fraction', s, 'steps', '1/%d (x%+d)(x%+d)' % (d, m, n2))
        g.many('fraction', n, mk)
    frac_make(10)
    def dec_make(n):
        def mk():
            m, n2 = nz(-6, 6), nz(-6, 6)
            f = R.choice([0.5, 0.25, 1.5, 2.5])
            T = [(str(f), X + '^2'), (('%g' % (f * (m + n2))), X), (('%g' % (f * m * n2)), '')]
            s = '%gx^2%+gx%+g' % (f, f * (m + n2), f * m * n2)
            return g.fac('decimal', s, 'nosteps-ok', 'decimal: the gate refuses')
        g.many('decimal', n, mk)
    dec_make(8)

    # ---- prime trinomials
    def prime_irr(n):
        def mk():
            a = R.choice([1, 1, 2, 3, 5])
            b, c = nz(-9, 9), nz(-9, 9)
            d = b * b - 4 * a * c
            if d <= 0 or isqrt(d) ** 2 == d or gcd(gcd(a, abs(b)), abs(c)) != 1:
                return False
            return g.fac('prime_irrational', poly([(a, X + '^2'), (b, X), (c, '')]), 'prime', 'disc %d' % d)
        g.many('prime_irrational', n, mk)
    def prime_cplx(n):
        def mk():
            a = R.choice([1, 1, 2, 3, 4, 5])
            b, c = nz(-6, 6), nz(1, 9)
            d = b * b - 4 * a * c
            if d >= 0 or gcd(gcd(a, abs(b)), abs(c)) != 1:
                return False
            return g.fac('prime_noreal', poly([(a, X + '^2'), (b, X), (c, '')]), 'prime', 'disc %d' % d)
        g.many('prime_noreal', n, mk)
    prime_irr(16)
    prime_cplx(14)
    # prime with two variables and quadratic form
    def prime_extra():
        g.fac('prime_2var', 'x^2+x*y+y^2', 'prime')
        g.fac('prime_2var', '2x^2+3x*y+4y^2', 'prime')
        g.fac('prime_2var', 'a^2+3a*b+5b^2', 'prime')
        g.fac('prime_qf', 'x^4+3x^2+5', 'prime')
        g.fac('prime_qf', 'x^4+x^2+2', 'prime')
        g.fac('prime_qf', 'x^4-3x^2-1', 'prime', 'real irrational roots in u; x^2 factor irrational')
        g.fac('prime_qf', 'x^6+5x^3+7', 'prime')
        g.fac('prime_qf', '2x^4+3x^2+4', 'prime')
    prime_extra()

    # ---- solve(trinomial=0): zero product
    solved = 0
    def solve_make(cls, n, source):
        # source: the factor() problems of that class already generated
        pool = [r for r in g.rows if r[0] == source and r[1].startswith('factor(')]
        R.shuffle(pool)
        k = 0
        for r in pool:
            if k >= n:
                break
            e = r[1][len('factor('):-1]
            # (var2: the solution is for x in terms of y, not offered; qf_x6: x^3+c = 0 is left over, a real root no line finds)
            if g.add(cls, 'solve(%s=0)' % e, 'nosteps-ok' if source.startswith(('var2', 'qf_x6')) else 'steps', 'solve'):
                k += 1
    for src in ('a1_++', 'a1_-+', 'a1_+-', 'a1_--', 'a1_largec', 'a1_primec', 'ac_prime_mixed', 'ac_comp_mixed', 'a_neg_-1', 'a_neg_-a',
                'gcf_number', 'gcf_both', 'psq_a1', 'psq_a>1', 'order', 'prime_irrational', 'prime_noreal', 'qf_x4_a1', 'qf_x6_a1', 'var2_a1', 'fraction'):
        solve_make('solve_' + src, 2, src)
    # with the variable given
    for src in ('a1_+-', 'ac_prime_mixed', 'gcf_number'):
        pool = [r for r in g.rows if r[0] == src and r[1].startswith('factor(')]
        for r in pool[2:4]:
            g.add('solve_var', 'solve(%s=0,x)' % r[1][len('factor('):-1], 'steps', 'solve')
    # not a zero on the right
    g.add('solve_rhs', 'solve(x^2+5x=-6)', 'steps', 'moved')
    g.add('solve_rhs', 'solve(x^2=5x-6)', 'steps', 'moved')
    g.add('solve_rhs', 'solve(2x^2=7x+4)', 'steps', 'moved')
    g.add('solve_rhs', 'solve(x^2-5x=-6,x)', 'steps', 'moved')
    # ---- two names, every term order, either name "leading" (trinomial-var task): a leading coefficient 1 in a name
    # (or in both) means the two-numbers method; none, the ac method. Note: "var2o A B C" for u^2, u*v, v^2
    import itertools
    orders = list(itertools.permutations(range(3)))
    def mk_var2o(kind, k):
        def mk():
            u, v = R.choice(letters)
            if R.random() < 0.5:
                u, v = v, u
            p, r, q, s2 = (R.randint(1, 4) for _ in range(4))
            if kind == 'a1': p = r = 1
            elif kind == 'c1': q = s2 = 1
            elif kind == 'both': p = r = 1; q = R.choice([1, 2, 3, -2, -3]); s2 = 1
            if kind != 'both': q *= R.choice([1, -1]); s2 *= R.choice([1, -1])
            A, C, B = p * r, q * s2, p * s2 + q * r
            if kind == 'neither' and (abs(A) == 1 or abs(C) == 1): return False
            if kind == 'c1' and (q != 1 or s2 != 1) and C != 1: return False
            if B == 0 or gcd(gcd(A, abs(B)), abs(C)) != 1 or B * B == 4 * A * C: return False
            T = [(A, u + '^2'), (B, u + '*' + v), (C, v + '^2')]
            T = [T[i] for i in orders[k % 6]]
            return g.fac('var2o_' + kind, poly(T), 'steps', 'var2o %d %d %d' % (A, B, C))
        return mk
    for kind in ('a1', 'c1', 'both', 'neither'):
        for k in range(6):
            g.many('var2o_' + kind, 7 if kind != 'both' else 5, mk_var2o(kind, k))
    return g.rows

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--seed', type=int, default=7)
    ap.add_argument('--tsv')
    ap.add_argument('--corpus')
    ap.add_argument('--exclude', nargs='*', default=[])
    a = ap.parse_args()
    excl = set()
    for f in a.exclude:
        try:
            for line in open(f, encoding='utf-8', errors='replace'):
                m = re.match(r'(?:== )?((?:factor|solve)\(.*?\))(?:\s{2,}\[|\s*#|\s*$)', line.strip())
                if m:
                    excl.add(norm(m.group(1)))
                elif line.strip() and not line.startswith('#'):
                    excl.add(norm(line.strip()))
        except OSError:
            pass
    rows = build(a.seed, excl)
    if a.tsv:
        with open(a.tsv, 'w', newline='\n') as f:
            for r in rows:
                f.write('\t'.join(r) + '\n')
    if a.corpus:
        with open(a.corpus, 'w', newline='\n') as f:
            f.write('# trinomial audit corpus: python tools/hostgiac/gen_trinomial_audit.py --seed %d --corpus <this file>\n' % a.seed)
            f.write('# factor(<expanded>)   # expect: <steps|prime|nosteps-ok>\n')
            for cls, prob, ex, note in rows:
                if prob.startswith('factor('):
                    fl = note if ex == 'steps' and re.match(r'(\d+\*)?\(', note) and '...' not in note and 'x^' not in note else ''
                    f.write('%s   # expect: %s%s\n' % (prob, ex, ' ; ' + fl if fl else ''))
    from collections import Counter
    c = Counter(r[0] for r in rows)
    sys.stderr.write('%d problems, %d classes\n' % (len(rows), len(c)))
    for k, v in sorted(c.items()):
        sys.stderr.write('  %-22s %d\n' % (k, v))

if __name__ == '__main__':
    main()
