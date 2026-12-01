#!/usr/bin/env python3
"""Polynomial-from-zeros steps checker: every line of the steps of expand(factors) and pcoeff([zeros])
(src/steps.cc, poly_zeros) proved by a second evaluation that does not go through steps.cc (the host
binary's plain evaluator, -p).

usage: polyzeroscheck.py <binary> <corpus> [more ...] [-q]
       polyzeroscheck.py --selftest <binary>
corpus: one problem per line, "problem  # expect: steps|nosteps" (# comment lines and blank lines
  skipped). Each problem runs as `<binary> -S -e "<problem>"`; its answer is the console's:
  `<binary> -k -p -e "<problem>"`.
Checked, per step (title | line):
  Write a factor for each zero   one factor per zero, in the list's order, and each is 0 at its zero
  Conjugates come in pairs: multiply first
                                 f*g=...=r: every side equal (evaluated), f and g are linear, one of them
                                 has an i or a root, r has real (rational) coefficients: no i, no sqrt
  Multiply two factors           L*R=terms=result: every side equal; the middle line has as many terms as
                                 L and R have terms multiplied (when it is shown); (restore) L and R binomials
                                 as written: the line after L*R has exactly their four products
  Stretch factor c*(P)=r: equal, and c is the problem's number factor
  Coefficients, highest power first
                                 [c0,...]: the coefficients of the last product, equal to the console's list;
                                 then (restore) "= P", the answer box: P is the last product, as it was written,
                                 and its coefficients are the list
  Complex Conjugate Root Theorem / Irrational Conjugate Theorem   x=r,x=c (pcoeff only, before the factors):
                                 r is a zero of the list; c is its conjugate (complex: conj(r) by the evaluator;
                                 irrational: the typed zero with its one sqrt(k) negated) and differs from r;
                                 c is none of the list's zeros
  Not listed: ...                x=c, the c of the theorem just before it
  and every zero of the list whose conjugate (as above) is missing gets exactly one theorem step
Across the steps: the factors the steps multiply (a conjugate pair's, each product's operands, each one
taken from the earlier result it came from) are exactly as many as the problem's, and their product times
the stretch factor is the problem (evaluated); one result is left; the last line equals the console's
answer. A problem tagged nosteps must have none. Output: PASS|FAIL per problem, a summary, exit 1 on
any FAIL.
"""
import re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

TIMEOUT = 60
STATS = dict(lines=0, sides=0, pairs=0, products=0, stretch=0, lists=0, refused=0, chains=0, theorems=0)
BIN = None


def run(args):
    return subprocess.run([BIN] + args, capture_output=True, text=True, timeout=TIMEOUT).stdout


def toplevel(s, seps):
    d, out = 0, []
    for i, c in enumerate(s):
        if c in '([{':
            d += 1
        elif c in ')]}':
            d -= 1
        elif d == 0 and c in seps:
            out.append(i)
    return out


def split_top(s, sep):
    cuts = [-1] + [i for i in toplevel(s, sep)] + [len(s)]
    return [s[a + 1:b] for a, b in zip(cuts, cuts[1:])]


def terms(s):
    """the terms of a sum: split before a + or - at the top level that follows an operand"""
    out, cur, d = [], '', 0
    for i, c in enumerate(s):
        if c in '([{':
            d += 1
        elif c in ')]}':
            d -= 1
        if d == 0 and c in '+-' and cur and cur[-1] not in '*^/(' and cur.strip():
            out.append(cur)
            cur = ''
        cur += c
    if cur:
        out.append(cur)
    return out


def cterms(s):
    """terms(s) with a complex number one term: x^2-5*x+(-2-3*i)*x+10+15*i has 4 (10+15*i is a number)"""
    out = []
    for t in terms(s):
        if out and re.fullmatch(r'[+-]\d*(\*?i|i/\d+)', t) and re.fullmatch(r'[+-]?[\d/]+', out[-1]):
            out[-1] += t
        else:
            out.append(t)
    return out


def strip(s):
    """s without the parentheses around all of it"""
    while s.startswith('(') and s.endswith(')'):
        d = 0
        for i, c in enumerate(s):
            d += (c == '(') - (c == ')')
            if d == 0 and i < len(s) - 1:
                return s
        s = s[1:-1]
    return s


def evals(exprs):
    """normal() of each expression, through the plain evaluator (one process)"""
    if not exprs:
        return []
    out = run(['-p', '-e', '[' + ','.join('normal(%s)' % e for e in exprs) + ']'])
    r = out.partition(' -> ')[2].strip()
    if not (r.startswith('[') and r.endswith(']')):
        raise ValueError('evaluator said: ' + out.strip()[:200])
    vals = split_top(r[1:-1], ',')
    if len(vals) != len(exprs):
        raise ValueError('evaluator gave %d values for %d expressions' % (len(vals), len(exprs)))
    return [v.strip() for v in vals]


def zeros_equal(pairs):
    """every (a,b) has normal(a-b) == 0"""
    vals = evals(['(%s)-(%s)' % p for p in pairs])
    return [v == '0' for v in vals]


def has_i(s):
    return bool(re.search(r'(?<![A-Za-z_])i(?![A-Za-z_0-9(])', s))


def real(s):
    return not has_i(s) and 'sqrt' not in s


def conj_of(z):
    """the conjugate of the typed zero z: conj(z) with an i; with one sqrt(k) of a number and no i, z with
    that sqrt negated (a+sqrt(b) -> a-sqrt(b)); else None"""
    if has_i(z):
        return 'conj(%s)' % z
    m = re.findall(r'sqrt\(([0-9/]+)\)', z)
    if len(m) == 1 and z.count('sqrt') == 1 and '^' not in z and 'sqrt' in evals([z])[0]:  # (sqrt(4) is 2: rational)
        return z.replace('sqrt(%s)' % m[0], '(-sqrt(%s))' % m[0])
    return None


class Bad(Exception):
    pass


def need(cond, msg):
    if not cond:
        raise Bad(msg)


def factors_of_arg(arg):
    """the problem expand(arg): (the polynomial factors as texts with powers repeated, the numbers as texts)"""
    fs, cs = [], []
    i, n = 0, len(arg)
    sign = ''
    if arg.startswith('-'):
        sign, i = '-', 1
    cur = ''
    toks = []
    d = 0
    while i < n:
        c = arg[i]
        if d == 0 and c == '*':
            toks.append(cur); cur = ''
        elif d == 0 and cur and (c == '(' or c.isalpha()) and (cur[-1] == ')' or cur[-1].isdigit() and c == '(' or cur[-1].isdigit() and c.isalpha() or cur[-1].isalpha() and c == '('):
            toks.append(cur); cur = c
            d += c == '('
        else:
            d += (c == '(') - (c == ')')
            cur += c
        i += 1
    toks.append(cur)
    for t in toks:
        m = re.fullmatch(r'(.*?)\^(\d+)', t)
        base, k = (m.group(1), int(m.group(2))) if m and (t.startswith('(') or t[0].isalpha()) else (t, 1)
        if re.fullmatch(r'[\d/]+', base):
            cs.append(t)
        else:
            fs += [base] * k
    cs.append(sign + '1')
    return fs, cs


def check_steps(problem, lines, answer):
    pc = problem.startswith('pcoeff(')
    inner = problem[problem.index('(') + 1:-1]
    if pc:
        zs = split_top(inner[1:-1], ',')
        nexp = len(zs)
        expect = '*'.join('(x-(%s))' % z for z in zs)
    else:
        fs, cs = factors_of_arg(inner)
        nexp = len(fs)
        expect = '*'.join(['(%s)' % c for c in cs] + ['(%s)' % f for f in fs])  # (explicit products: -p has no implicit multiplication)
    pieces, stretch, last, thm = [], None, None, []
    if pc:  # every zero whose conjugate is missing is named by a theorem step, once
        want = []
        for z in zs:
            c = conj_of(z)
            if c is not None and not zeros_equal([(c, z)])[0] and not any(zeros_equal([(c, w) for w in zs])) and not any(zeros_equal([(z, w) for w in want])):
                want.append(z)
        got = [t for t, _ in lines if t.endswith('Theorem')]
        need(len(got) == len(want), '%d theorem steps, %d zeros without their conjugate' % (len(got), len(want)))
    title0 = None  # (the title of the line before)
    for title, text in lines:
        if title != CL:
            title0 = title
        parts = split_top(text, '=') if title != CL else [text]
        STATS['lines'] += 1
        if title == 'Write a factor for each zero':
            need(pc, 'factor line in expand')
            fl = split_top(text, '*')
            need(len(fl) == len(zs), 'factor count %d != zeros %d' % (len(fl), len(zs)))
            vals = evals(['subst(%s,x=%s)' % (f, z) for f, z in zip(fl, zs)])
            need(all(v == '0' for v in vals), 'a factor is not 0 at its zero: ' + text)
            STATS['sides'] += len(fl)
            if len(fl) == 1:  # nothing to multiply
                pieces.append((strip(text), [text]))
                last = text
        elif title in ('Complex Conjugate Root Theorem', 'Irrational Conjugate Theorem'):
            need(pc and not pieces and last is None, 'theorem step outside pcoeff or after the factors')
            zc = split_top(text, ',')
            need(len(zc) == 2 and all(z.startswith('x=') for z in zc), 'theorem line: ' + text)
            r, c = zc[0][2:], zc[1][2:]
            ins = zeros_equal([(r, z) for z in zs])
            need(any(ins), 'theorem names a zero not in the list: ' + r)
            k = ins.index(True)
            need(conj_of(zs[k]) is not None and (title[0] == 'C') == has_i(zs[k]), 'theorem for a zero with no conjugate, or the wrong theorem: ' + zs[k])
            need(zeros_equal([(c, conj_of(zs[k]))])[0], 'not the conjugate: %s of %s' % (c, r))
            need(not zeros_equal([(c, r)])[0], 'the conjugate is the zero itself: ' + text)
            need(not any(zeros_equal([(c, z) for z in zs])), 'the conjugate is in the list: ' + c)
            thm.append(c)
            STATS['theorems'] += 1
        elif title == 'Not listed: only the given zeros are used':
            need(thm and text == 'x=' + thm[-1], 'not-listed line is not the conjugate just named: ' + text)
        elif title == 'Conjugates come in pairs: multiply first':
            need(len(parts) >= 2, 'pair line too short')
            ops = split_top(parts[0], '*')
            need(len(ops) == 2, 'pair is not two factors: ' + parts[0])
            ok = zeros_equal([(parts[0], p) for p in parts[1:]])
            need(all(ok), 'a side of the pair line differs: ' + text)
            STATS['sides'] += len(parts) - 1
            need(real(parts[-1]), 'pair result is not real: ' + parts[-1])
            need(not (real(ops[0]) and real(ops[1])), 'pair of real factors')
            for f in ops:  # linear in x
                need(len(re.findall(r'x\^', f)) == 0, 'pair factor not linear: ' + f)
            pieces.append((strip(parts[-1]), list(ops)))
            STATS['pairs'] += 1
            last = parts[-1]
        elif title == 'Multiply two factors':
            ops = split_top(parts[0], '*')
            need(len(ops) == 2, 'product is not two operands: ' + parts[0])
            ok = zeros_equal([(parts[0], p) for p in parts[1:]])
            need(all(ok), 'a side of the product line differs: ' + text)
            STATS['sides'] += len(parts) - 1
            tt = [len(terms(strip(o))) for o in ops]
            if tt == [2, 2]:  # (restore) binomial times binomial (x-(1+sqrt(3)) is x and -(1+sqrt(3))): its four products shown
                need(len(cterms(parts[1])) == 4, 'binomial times binomial without its four products: ' + text)
            if len(parts) == 3:  # the terms as typed, or as the evaluator combines them (2+3i is one number)
                tt = [len(terms(strip(o))) for o in ops]
                tn = [len(terms(v)) for v in evals(ops)]
                lo, hi = min(tt[0], tn[0]) * min(tt[1], tn[1]), max(tt[0], tn[0]) * max(tt[1], tn[1])
                need(lo <= len(terms(parts[1])) <= hi, 'distribution has %d terms, expected %d to %d: %s' % (len(terms(parts[1])), lo, hi, parts[1]))
            got = []
            for op in ops:
                for k, (r, fl) in enumerate(pieces):
                    if r == strip(op):
                        got += fl
                        del pieces[k]
                        break
                else:
                    got.append(op)
            pieces.append((strip(parts[-1]), got))
            STATS['products'] += 1
            last = parts[-1]
        elif title in ('Stretch factor', 'Reflection', 'Stretch factor and reflection'):
            need(len(parts) == 2, 'stretch line')
            ops = split_top(parts[0], '*')
            need(len(ops) == 2, 'stretch line: ' + text)
            c = strip(ops[0])  # (review-fixes: -1 a reflection, another negative number a stretch and a reflection)
            need(title == ('Reflection' if c == '-1' else 'Stretch factor and reflection' if c.startswith('-') else 'Stretch factor'),
                 'the title "%s" is not the number %s\'s' % (title, c))
            if not pieces:  # a number times one factor
                pieces.append((strip(ops[1]), [ops[1]]))
            need(len(pieces) == 1 and pieces[0][0] == strip(ops[1]), 'stretch factor not applied to the last result: ' + text)
            need(zeros_equal([(parts[0], parts[1])])[0], 'stretch line differs: ' + text)
            stretch = ops[0]
            pieces[0] = (strip(parts[1]), pieces[0][1])
            STATS['stretch'] += 1
            last = parts[1]
        elif title == CL:
            box = None
            if pc and text.startswith('[') and '=' in text:  # (restore) the answer box after the list
                text, box = text.split('=', 1)
            need(pc and last is not None and text.startswith('[') and text.endswith(']'), 'coefficient list')
            need(box is not None, 'no answer box polynomial after the list')
            need(zeros_equal([(box, last)])[0] and (box == strip(last) or title0 == F), 'the answer box %s is not the last product %s' % (box, last))
            cl = split_top(text[1:-1], ',')
            deg = len(cl) - 1
            need(deg == len(zs), 'degree %d != number of zeros %d' % (deg, len(zs)))
            al = answer.partition('poly1[')[2].rstrip(']')
            al = split_top(al, ',')
            need(len(al) == len(cl) and all(zeros_equal(list(zip(cl, [a.strip() for a in al])))), 'list differs from the console: %s vs %s' % (text, answer))
            lc = evals(['coeff(%s,x,%d)' % (box, deg - k) for k in range(len(cl))])
            need(all(zeros_equal(list(zip(cl, lc)))), 'list is not the last product\'s coefficients')
            STATS['lists'] += 1
        else:
            raise Bad('unknown step title: ' + title)
    need(len(pieces) == 1, '%d results left, not 1' % len(pieces))
    got = pieces[0][1]
    need(len(got) == nexp, 'multiplies %d factors, the problem has %d: %s' % (len(got), nexp, got))
    prod = '*'.join('(%s)' % f for f in got)
    c = stretch if stretch else '1'
    need(zeros_equal([('(%s)*%s' % (c, prod), expect)])[0], 'the factors times the stretch factor are not the problem')
    if not pc:
        need(zeros_equal([(pieces[0][0], answer)])[0], 'last line is not the answer')
    STATS['chains'] += 1


def one(job):
    problem, expect = job
    out = run(['-S', '-e', problem])
    head = out.splitlines()[0] if out else ''
    if 'NO STEPS' in head:
        if expect == 'nosteps':
            STATS['refused'] += 1
            return 'PASS', problem, 'refused'
        return 'FAIL', problem, 'no steps, expected steps'
    if expect == 'nosteps':
        return 'FAIL', problem, 'has steps, expected none'
    lines = []
    for ln in out.splitlines()[1:]:
        if ln.startswith('   FlowCE answer:'):
            continue
        if ln.startswith('  = ') and lines:  # a line going on with the step's
            lines[-1] = (lines[-1][0], lines[-1][1] + '=' + ln[4:])
            continue
        m = re.match(r'  (.*?):  (.*)$', ln)
        if not m:
            return 'FAIL', problem, 'unparsed line: ' + ln
        lines.append((m.group(1), m.group(2)))
    ans = run(['-k', '-p', '-e', problem]).partition(' -> ')[2].strip()
    try:
        check_steps(problem, lines, ans)
    except (Bad, ValueError) as e:
        return 'FAIL', problem, str(e)
    return 'PASS', problem, '%d steps' % len(lines)


# --selftest: wrong outputs the checker must flag (and one right one it must pass): (problem, lines, answer, the error's words or None)
M, P, F = 'Multiply two factors', 'Conjugates come in pairs: multiply first', 'Write a factor for each zero'
CL = 'Coefficients, highest power first'
CT, IT, NL = 'Complex Conjugate Root Theorem', 'Irrational Conjugate Theorem', 'Not listed: only the given zeros are used'
SELF = [
    ('expand((x-3)(x-5))', [(M, '(x-3)*(x-5)=x^2-5*x-3*x+15=x^2-8*x+15')], 'x^2-8*x+15', None),
    ('expand((x-3)(x-5))', [(M, '(x-3)*(x-5)=x^2-8*x+16')], 'x^2-8*x+15', 'differs'),
    ('expand((x-3)(x-5))', [(M, '(x-3)*(x-5)=x^2-5*x-3*x-15=x^2-8*x+15')], 'x^2-8*x+15', 'differs'),
    ('expand((x-3)(x-5))', [(M, '(x-3)*(x-5)=x^2-8*x+15=x^2-8*x+15')], 'x^2-8*x+15', 'four products'),
    ('expand((x-1)(x+1)(x-4))', [(M, '(x-1)*(x+1)=x^2+x-x-1=x^2-1')], 'x^3-4*x^2-x+4', 'multiplies 2 factors'),
    ('expand((x-1)(x+1)(x-4))', [(M, '(x-1)*(x+1)=x^2+x-x-1=x^2-1'), (M, '(x^2-1)*(x+4)=x^3+4*x^2-x-4')], 'x^3-4*x^2-x+4', 'not the problem'),
    ('expand((x-1)(x+1)(x-4))', [(M, '(x-1)*(x+1)=x^2+x-x-1=x^2-1'), (M, '(x^2+3)*(x-4)=x^3-4*x^2+3*x-12')], 'x^3-4*x^2-x+4', 'results left'),
    ('expand(5(x-2)(x+1))', [(M, '(x-2)*(x+1)=x^2+x-2*x-2=x^2-x-2'), ('Stretch factor', '3*(x^2-x-2)=3*x^2-3*x-6')], '5*x^2-5*x-10', 'not the problem'),
    ('expand(-(x-2)(x+1))', [(M, '(x-2)*(x+1)=x^2+x-2*x-2=x^2-x-2'), ('Stretch factor', '(-1)*(x^2-x-2)=-x^2+x+2')], '-x^2+x+2', 'is not the number'),
    ('expand(-3(x-2)(x+1))', [(M, '(x-2)*(x+1)=x^2+x-2*x-2=x^2-x-2'), ('Reflection', '(-3)*(x^2-x-2)=-3*x^2+3*x+6')], '-3*x^2+3*x+6', 'is not the number'),
    ('expand(-(x-2)(x+1))', [(M, '(x-2)*(x+1)=x^2+x-2*x-2=x^2-x-2'), ('Reflection', '(-1)*(x^2-x-2)=-x^2+x+2')], '-x^2+x+2', None),
    ('expand((x-i)(x-2i))', [(P, '(x-i)*(x-2*i)=x^2-3*i*x-2')], 'x^2-3*i*x-2', 'not real'),
    ('expand((x-(2+3i))(x-(2-3i)))', [(P, '(x-(2+3*i))*(x-(2-3*i))=((x-2)-3*i)*((x-2)+3*i)=(x-2)^2+9=x^2-4*x+13')], 'x^2-4*x+13', None),
    ('expand((x-(2+3i))(x-(2-3i)))', [(P, '(x-(2+3*i))*(x-(2-3*i))=((x-2)-3*i)*((x-2)+3*i)=(x-2)^2+9=x^2-4*x+14')], 'x^2-4*x+13', 'differs'),
    ('pcoeff([3,5])', [(F, '(x-3)*(x-3)'), (M, '(x-3)*(x-5)=x^2-5*x-3*x+15=x^2-8*x+15'), (CL, '[1,-8,15]=x^2-8*x+15')], 'poly1[1, -8, 15]', 'not 0 at its zero'),
    ('pcoeff([3,5])', [(F, '(x-3)*(x-5)'), (M, '(x-3)*(x-5)=x^2-5*x-3*x+15=x^2-8*x+15'), (CL, '[1,-8,16]=x^2-8*x+15')], 'poly1[1, -8, 15]', 'differs from the console'),
    ('pcoeff([3,5])', [(F, '(x-3)*(x-5)'), (M, '(x-3)*(x-5)=x^2-5*x-3*x+15=x^2-8*x+15')], 'poly1[1, -8, 15]', None),
    # (restore) binomial times binomial: the four products
    ('expand((x-2)(x-(1+sqrt(3))))', [(M, '(x-2)*(x-(1+sqrt(3)))=x^2-sqrt(3)*x-3*x+2*sqrt(3)+2')], 'x^2-sqrt(3)*x-3*x+2*sqrt(3)+2', 'four products'),
    ('expand((x-2)(x-(1+sqrt(3))))', [(M, '(x-2)*(x-(1+sqrt(3)))=x^2-x-sqrt(3)*x-2*x+2+2*sqrt(3)=x^2-sqrt(3)*x-3*x+2*sqrt(3)+2')], 'x^2-sqrt(3)*x-3*x+2*sqrt(3)+2', 'four products'),
    # (restore) the answer box
    ('pcoeff([3,5])', [(F, '(x-3)*(x-5)'), (M, '(x-3)*(x-5)=x^2-5*x-3*x+15=x^2-8*x+15'), (CL, '[1,-8,15]')], 'poly1[1, -8, 15]', 'no answer box'),
    ('pcoeff([3,5])', [(F, '(x-3)*(x-5)'), (M, '(x-3)*(x-5)=x^2-5*x-3*x+15=x^2-8*x+15'), (CL, '[1,-8,15]=x^2-8*x+16')], 'poly1[1, -8, 15]', 'is not the last product'),
    # (restore) the conjugate theorems
    ('pcoeff([2+3i])', [(CT, 'x=2+3*i,x=2-3*i'), (NL, 'x=2-3*i'), (F, '(x-(2+3*i))')], 'poly1[1, -2-3*i]', None),
    ('pcoeff([2+3i])', [(CT, 'x=2+3*i,x=-2+3*i'), (NL, 'x=-2+3*i'), (F, '(x-(2+3*i))')], 'poly1[1, -2-3*i]', 'not the conjugate'),
    ('pcoeff([2+3i])', [(F, '(x-(2+3*i))')], 'poly1[1, -2-3*i]', '0 theorem steps, 1 zeros'),
    ('pcoeff([2+3i,2-3i])', [(CT, 'x=2+3*i,x=2-3*i'), (NL, 'x=2-3*i'), (F, '(x-(2+3*i))*(x-(2-3*i))')], 'poly1[1, -4, 13]', '1 theorem steps, 0 zeros'),
    ('pcoeff([1+sqrt(3)])', [(IT, 'x=1+sqrt(3),x=1-sqrt(3)'), (NL, 'x=1-sqrt(3)'), (F, '(x-(1+sqrt(3)))')], 'poly1[1, -1-sqrt(3)]', None),
    ('pcoeff([1+sqrt(3)])', [(IT, 'x=1+sqrt(3),x=-1+sqrt(3)'), (NL, 'x=-1+sqrt(3)'), (F, '(x-(1+sqrt(3)))')], 'poly1[1, -1-sqrt(3)]', 'not the conjugate'),
    ('pcoeff([1+sqrt(3)])', [(CT, 'x=1+sqrt(3),x=1-sqrt(3)'), (NL, 'x=1-sqrt(3)'), (F, '(x-(1+sqrt(3)))')], 'poly1[1, -1-sqrt(3)]', 'wrong theorem'),
    ('pcoeff([1+sqrt(3)])', [(IT, 'x=1+sqrt(3),x=1-sqrt(3)'), (NL, 'x=1+sqrt(3)'), (F, '(x-(1+sqrt(3)))')], 'poly1[1, -1-sqrt(3)]', 'not-listed line'),
]


def selftest():
    bad = 0
    for problem, lines, ans, want in SELF:
        try:
            check_steps(problem, lines, ans)
            got = None
        except (Bad, ValueError) as e:
            got = str(e)
        ok = (got is None) if want is None else (got is not None and want in got)
        bad += not ok
        print('%s  selftest %s %s -> %s' % ('PASS' if ok else 'FAIL', problem, lines[-1][1][:40], got or 'accepted'))
    print('selftest: %d outputs, %d mistakes' % (len(SELF), bad))
    return 1 if bad else 0


def main():
    global BIN
    if len(sys.argv) > 2 and sys.argv[1] == '--selftest':
        BIN = sys.argv[2]
        return selftest()
    args = [a for a in sys.argv[1:] if a != '-q']
    quiet = '-q' in sys.argv
    if len(args) < 2:
        print(__doc__)
        return 2
    BIN = args[0]
    jobs = []
    for f in args[1:]:
        for ln in open(f, encoding='utf-8'):
            ln = ln.rstrip('\r\n')
            if not ln.strip() or ln.lstrip().startswith('#'):
                continue
            m = re.fullmatch(r'(.*?)\s+# expect: (steps|nosteps)\s*', ln)
            if not m:
                print('FAIL  malformed corpus line: ' + ln)
                return 1
            jobs.append((m.group(1), m.group(2)))
    with ThreadPoolExecutor(max_workers=6) as ex:
        res = list(ex.map(one, jobs))
    bad = 0
    for st, p, why in res:
        if st != 'PASS':
            bad += 1
        if st != 'PASS' or not quiet:
            print('%s  %s  [%s]' % (st, p, why))
    print('%d problems: %d pass, %d fail' % (len(res), len(res) - bad, bad))
    print('verified: ' + ', '.join('%d %s' % (v, k) for k, v in STATS.items()))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
