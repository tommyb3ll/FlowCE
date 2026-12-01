#!/usr/bin/env python3
"""Complex-zeros steps checker (Algebra 2 Standard 7): csolve(...) and cfactor(...) steps proved by a
second evaluation that does not go through src/steps.cc (the host binary's plain evaluator, -p -f).

usage: czcheck.py <binary> <corpus> [-q]
corpus: one problem per line, csolve(...) or cfactor(...), # comments. Problems after a comment line
  holding the word "refused" must have no steps; the others must have steps.
Each problem runs as `<binary> -S -e "<problem>"`; P is its polynomial (the equation's sides
subtracted). Every math line of the steps is checked, none is trusted because the engine printed it:
  v=a (alone or in a list, a +- line as its two values)   a is a zero of P: subst(P,v=a) is 0
  an equation A=B in v (x^2=-9, x^2+2x+4=0, a=b chain)    all sides equal (an identity), or A-B divides P
  sqrt(d)=B                                               B^2 = d
  "Zero product property" f1=0,f2=0                       each f divides P
  "Fundamental Theorem: degree n, n zeros" list           n is P's degree, the list has n zeros, and
                                                          lcoeff(P) prod(v-a) = P (the zeros with repeats)
  "A double/triple/repeated root" v=a                     (v-a)^k divides P, (v-a)^(k+1) does not (k 2, 3; >= 4)
  csolve's last line                                      the console's zeros (FlowCE answer), as a set
  cfactor's last line "Check"  (Q)=(P)                     Q = P, Q = the console's answer, as many factors with v
  cfactor's line before it  P=Q'                          (restore) Q' is Q, and its factors are the console's
                                                          answer's factors, as text, up to order
Output: PASS|FAIL|NOSTEPS-OK problem [reasons], then a summary; exit 1 on any FAIL.
"""
import os, re, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import factorcheck as fc  # (its text helpers: toplevel, split_top, explicit, count_factors)

PM = '±'
MATCH = []  # (restore) (the last line's factors, the console's) of the problem being checked
STATS = dict(zeros=0, equations=0, identities=0, roots=0, zpp=0, counts=0, repeats=0, last=0, checks=0, factors=0)


def call_args(prob):
    """csolve(e[,v]) / cfactor(e): kind, P, v"""
    k = prob.index('(')
    kind, inner = prob[:k], prob[k + 1:-1]
    parts = fc.split_top(inner, ',')
    names = set(re.findall(r'(?<![a-z])([a-hj-z])(?![a-z(])', parts[0]))  # (csolve-missing-roots: csolve(t^2+4=0) is in t)
    v = parts[1] if len(parts) > 1 else names.pop() if len(names) == 1 else 'x'
    sides = fc.split_top(parts[0], '=')
    P = '(%s)-(%s)' % (fc.explicit(sides[0]), fc.explicit(sides[1])) if len(sides) == 2 else fc.explicit(sides[0])
    return kind, P, v


def parse(text):
    """[(title, math)] of the -S output (a continuation line: title ''), ok, the console's answer"""
    steps, ok, ans = [], False, None
    for line in text.split('\n'):
        line = line.rstrip('\r')
        if line.startswith('== '):
            ok = '[ok' in line
        elif line.startswith('   FlowCE answer: '):
            ans = line[len('   FlowCE answer: '):]
        elif line.startswith('  '):
            s = line.strip()
            if s.startswith('= '):
                steps.append(('', s[2:]))
            elif ':  ' in s:
                t, m = s.rsplit(':  ', 1)
                steps.append((t, m))
    return steps, ok, ans


def values(item, v):
    """a (v=a), two for a +- line, else None"""
    sides = fc.split_top(item, '=')
    if len(sides) != 2 or sides[0] != v:
        return None
    a = sides[1]
    plus = re.sub(r'(^|\()' + PM, lambda m: m.group(1), a).replace(PM, '+')  # (+-3i: 3i, not +3i: giac reads a leading + otherwise)
    return ['(%s)' % plus, '(%s)' % a.replace(PM, '-')] if PM in a else ['(%s)' % a]


def plan(kind, P, v, steps, ans):
    """the checks: (expression for the plain evaluator, expected '0' or 'nonzero', reason)"""
    ck = []
    Z = lambda e, why: ck.append(('normal(%s)' % e, '0', why))
    zero = lambda a, why: (Z('subst(%s,%s,%s)' % (P, v, a), why), STATS.__setitem__('zeros', STATS['zeros'] + 1))
    divides = lambda f, why: Z('rem(expand(%s),expand(%s),%s)' % (P, f, v), why)
    last = None
    for title, m in steps:
        if title.startswith('Identify a, b') or title.startswith('Quadratic form') or title.startswith('SOAP'):
            continue
        items = fc.split_top(m, ',')
        if title.startswith('Fundamental Theorem'):
            n = re.search(r'degree (\d+)', title)
            zs = [values(i, v) for i in items]
            if not n or None in zs or len(zs) != int(n.group(1)):
                return None, 'count line: %s / %s' % (title, m)
            Z('degree(expand(%s),%s)-%s' % (P, v, n.group(1)), 'degree is n')
            Z('lcoeff(expand(%s),%s)*%s-expand(%s)' % (P, v, '*'.join('(%s-(%s))' % (v, z[0]) for z in zs), P), 'the n zeros with repeats')
            STATS['counts'] += 1
        if title.startswith('A double root') or title.startswith('A triple root') or title.startswith('A repeated root'):
            a = values(m, v)[0]
            k = 2 if 'double' in title else 3 if 'triple' in title else 4
            divides('(%s-(%s))^%d' % (v, a, k), 'multiplicity')
            if k < 4:
                ck.append(('normal(rem(expand(%s),expand((%s-(%s))^%d),%s))' % (P, v, a, k + 1, v), 'nonzero', 'multiplicity exactly %d' % k))
            STATS['repeats'] += 1
        if title.startswith('Zero product'):
            for i in items:
                divides(fc.split_top(i, '=')[0], 'zero product factor')
                STATS['zpp'] += 1
            continue
        if m.startswith('sqrt(') and '=' in m:
            a, b = fc.split_top(m, '=')
            Z('(%s)^2-(%s)' % (b, a[5:-1]), 'sqrt of a negative')
            STATS['roots'] += 1
            continue
        for i in items:
            vs = values(i, v)
            if vs:
                for a in vs:
                    zero(a, 'a zero')
                continue
            sides = fc.split_top(i, '=')
            if len(sides) < 2:
                continue
            if re.search(r'\b%s\b' % re.escape(v), i) and len(sides) == 2:  # an equation in v: an identity or a divisor of P
                ck.append(('normal(%s-(%s))' % (sides[0], sides[1]), 'eq', (sides[0], sides[1])))
                STATS['equations'] += 1
            else:
                for s in sides[1:]:
                    Z('(%s)-(%s)' % (sides[0], s), 'identity')
                STATS['identities'] += 1
        last = (title, m)
    if last is None:
        return None, 'no steps'
    if kind == 'csolve':
        mine = [values(i, v) for i in fc.split_top(last[1], ',')]
        theirs = [values(i.strip(), v) for i in fc.split_top(ans or '', ',')]
        if None in mine or None in theirs or len(mine) != len(theirs):
            return None, 'last line %s is not the answer %s' % (last[1], ans)
        # the same set: each of the console's zeros is one of the last line's (no repeats in either)
        Z('%s-%s' % ('*'.join('(%s-%s)' % (v, a[0]) for a in mine), '*'.join('(%s-%s)' % (v, b[0]) for b in theirs)), 'last line = console answer (as a set)')
        STATS['last'] += 1
    else:
        if not last[0].startswith('Check'):
            return None, 'cfactor ends without the check'
        Q, R = fc.split_top(last[1], '=')
        # (restore) the line before the check ends with the console's factors, as the console writes them
        prev = [m for t, m in steps[:-1]]
        pq = fc.split_top(prev[-1], '=')[-1] if prev else ''
        while pq.startswith('(') and pq.endswith(')') and fc.split_top(pq[1:-1], '*') and pq[1:-1].count('(') == pq[1:-1].count(')') and len(fc.split_top(pq, '*')) == 1:
            pq = pq[1:-1]  # (giac's printing of P=Q wraps Q: ((x-2)*(x+2)))
        def fs(e):  # the factors as text, sorted; a number over n at the end, (...)/4, as the factor 1/n
            f = [t.strip() for t in fc.split_top(e, '*')]
            m = re.fullmatch(r'(.*\))/(\d+)', f[-1]) if f else None
            if m:
                f[-1:] = [m.group(1), '1/' + m.group(2)]
            if f and f[0].startswith('-('):  # -(x-3i)*(x+3i): the sign is a factor -1
                f[:1] = ['-1', f[0][1:]]
            return sorted(f)
        if pq != Q:
            return None, 'the check does not multiply the last line: %s vs %s' % (Q, pq)
        mine, theirs = fs(pq), fs(fc.implicit(ans or ''))
        if len(mine) != len(theirs):
            return None, 'the last line before the check %s has not the console factors %s' % (pq, ans)
        # each factor of the last line is one of the console's (equal values; giac writes x-2i sqrt(3) as
        # x+2(-i)sqrt(3)): a permutation found below by the evaluator (cfmatch)
        MATCH.append((mine, theirs))
        STATS['factors'] += 1
        Z('(%s)-(%s)' % (Q, P), 'check: Q = P')
        Z('(%s)-(%s)' % (Q, fc.implicit(ans)), 'check: Q = the console answer')
        has = lambda s: bool(re.search(r'\b%s\b' % re.escape(v), s))
        fc.has_var = has  # (i is a number here, not a name)
        if fc.count_factors(Q) != fc.count_factors(fc.implicit(ans)):
            return None, 'factor count %d, console %d' % (fc.count_factors(Q), fc.count_factors(ans))
        STATS['checks'] += 1
    return ck, None


def evaluate(binary, exprs):
    fd, path = tempfile.mkstemp(suffix='.in', prefix='czcheck_')
    os.close(fd)
    try:
        with open(path, 'w', encoding='utf-8', newline='\n') as f:
            f.write('\n'.join(exprs) + '\n')
        p = subprocess.run([binary, '-p', '-f', path], capture_output=True, timeout=300, cwd=tempfile.gettempdir())
        out = p.stdout.decode('utf-8', 'replace').split('\n')
    finally:
        os.unlink(path)
    res, k = {}, 0
    for line in out:
        line = line.rstrip('\r')
        if k < len(exprs) and line.startswith(exprs[k] + ' -> '):
            res[k] = line[len(exprs[k]) + 4:].strip()
            k += 1
    return res


def main(argv):
    quiet = '-q' in argv
    args = [a for a in argv if a != '-q']
    if len(args) != 2:
        print(__doc__)
        return 2
    binary, corpus = args
    probs, refuse = [], False
    for line in open(corpus, encoding='utf-8'):
        line = line.strip()
        if line.startswith('#'):
            refuse = refuse or 'refused' in line
        elif line:
            probs.append((line, refuse))
    fails = npass = nref = 0
    for prob, refuse in probs:
        out = subprocess.run([binary, '-S', '-e', prob], capture_output=True, timeout=60, cwd=tempfile.gettempdir()).stdout.decode('utf-8', 'replace')
        steps, ok, ans = parse(out)
        if refuse or not ok:
            good = refuse and not ok
            fails += not good
            nref += good
            if not quiet or not good:
                print('%s  %s%s' % ('NOSTEPS-OK' if good else 'FAIL', prob, '' if good else ('  (expected no steps)' if ok else '  (no steps)')))
            continue
        kind, P, v = call_args(prob)
        MATCH.clear()
        ck, err = plan(kind, P, v, steps, ans)
        errs = [err] if err else []
        for mine, theirs in MATCH:  # each factor of the last line equals one of the console's, one to one
            pairs = [(a, b) for a in mine for b in theirs]
            r = evaluate(binary, ['normal((%s)-(%s))' % p for p in pairs])
            left = list(range(len(theirs)))
            for i in range(len(mine)):
                k = next((k for k in left if r.get(i * len(theirs) + k) == '0'), None)
                if k is None:
                    errs.append('factor %s of the last line is none of the console factors %s' % (mine[i], ans))
                    break
                left.remove(k)
        if ck:
            # an equation: an identity (its difference is 0) or a divisor of P; one more evaluation for it
            res = evaluate(binary, [c[0] for c in ck])
            more = [(j, 'normal(rem(expand(%s),expand((%s)-(%s)),%s))' % (P, c[2][0], c[2][1], v)) for j, c in enumerate(ck) if c[1] == 'eq' and res.get(j) != '0']
            res2 = evaluate(binary, [e for _, e in more]) if more else {}
            for j, c in enumerate(ck):
                r = res.get(j)
                if c[1] == '0' and r != '0':
                    errs.append('%s: %s -> %s' % (c[2], c[0], r))
                elif c[1] == 'nonzero' and (r is None or r == '0'):
                    errs.append('%s: %s -> %s' % (c[2], c[0], r))
            for k, (j, e) in enumerate(more):
                if res2.get(k) != '0':
                    errs.append('equation neither an identity nor a divisor of P: %s=%s' % ck[j][2])
        if errs:
            fails += 1
            print('FAIL  %s  %s' % (prob, '; '.join(errs)))
        else:
            npass += 1
            if not quiet:
                print('PASS  %s' % prob)
    print('%d problems: %d pass, %d refused as expected, %d fail' % (len(probs), npass, nref, fails))
    print('verified: ' + ', '.join('%s %d' % kv for kv in STATS.items()))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
