#!/usr/bin/env python3
"""Completing-the-square checker: the second method F4 offers for a quadratic equation (steps.cc,
cs_solve), proved line by line by a second evaluation that does not go through steps.cc (the host
binary's plain evaluator, -p -f).

usage: cscheck.py <binary> <corpus> [-q] [--golden FILE]
corpus: one problem per line, "solve(<equation>)  # expect: method|nomethod" (# comments and blank
  lines skipped). Each problem runs as `<binary> -S -e problem` with STEPS_METHOD=1 (the second
  method) and without (the first).
  method:   the header "method 2 of 2: completing the square" is there (and "method 1 of 2:
            quadratic formula" for the first run, with the same console answer), and
              - every line that is an equation in x (a "+-" line is two equations, a comma list is
                one set) has the same real solution set as the problem (each root substituted
                back into the problem, same number of roots);
              - every line without x is a true fact ((6/2)^2=9, (-16)<0);
              - the roots of the last line satisfy the problem and equal the console's answer
                (-k -p) value by value; with no real solution (port30, as 3.0's formula): the fact
                that the right side is negative ((-4)<0), then every later line's complex solutions
                (csolve) satisfy the problem, as many as the problem's, and the last line's roots and
                the console's are those complex solutions (each substituted back, the same count).
  nomethod: no "completing the square" in the output of either run.
  --golden FILE: write the second method's -S outputs (times stripped) to FILE, or compare with it
  if FILE exists and --regen is not given.
Output: PASS|FAIL problem [reason] per problem, then a count line. Exit 1 on any FAIL.
"""
import os, re, subprocess, sys, tempfile

TIMEOUT = 120


def run(binary, args, env_method=None):
    env = dict(os.environ)
    if env_method is not None:
        env['STEPS_METHOD'] = str(env_method)
    p = subprocess.run([binary] + args, capture_output=True, timeout=TIMEOUT, env=env, cwd=tempfile.gettempdir())
    return p.stdout.decode('utf-8', 'replace').replace('\r', '')


def evaluate(binary, exprs):
    """{expr: result text} from the plain evaluator, one process for all of them"""
    exprs = sorted(set(exprs))
    if not exprs:
        return {}
    fd, path = tempfile.mkstemp(suffix='.in', prefix='cscheck_')
    os.close(fd)
    try:
        with open(path, 'w', encoding='utf-8', newline='\n') as f:
            f.write('\n'.join(exprs) + '\n')
        out = run(binary, ['-p', '-f', path]).split('\n')
    finally:
        os.unlink(path)
    res, k = {}, 0
    for line in out:
        if k < len(exprs) and line.startswith(exprs[k] + ' -> '):
            res[exprs[k]] = line[len(exprs[k]) + 4:].strip()
            k += 1
    return res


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


def split_top(s, sep=','):
    cuts = [-1] + toplevel(s, sep) + [len(s)]
    return [s[cuts[i] + 1:cuts[i + 1]].strip() for i in range(len(cuts) - 1)]


def sides(eq):
    i = toplevel(eq, '=')
    if len(i) != 1:
        return None
    return eq[:i[0]], eq[i[0] + 1:]


def expand_pm(eq):
    if '±' not in eq:
        return [eq]
    eq = re.sub(r'(?<![\w)])±', '0±', eq)  # (=+sqrt(7) is not read as an equation: 0+sqrt(7))
    return [eq.replace('±', '+'), eq.replace('±', '-')]


def parse_steps(text):
    """(header, [math of each step line], answer) from a -S output"""
    lines = text.split('\n')
    head = [l for l in lines if l.startswith('== ')]
    meth = [l.strip() for l in lines if l.startswith('   method ')]
    math, ans = [], None
    for l in lines:
        if l.startswith('   FlowCE answer:'):
            ans = l.split(':', 1)[1].strip()
        elif l.startswith('  = '):
            math.append(l[4:].strip())
        elif l.startswith('  ') and not l.startswith('   '):
            m = l[2:]
            j = m.find(':  ')
            math.append(m[j + 3:].strip() if j >= 0 else m.strip())
    return (head[0] if head else ''), meth, math, ans


def rootlist(r):
    """the exact roots of the plain evaluator's list[a,b] (or [a,b], or [])"""
    r = r.strip()
    if r.startswith('list'):
        r = r[4:]
    return split_top(r[1:-1]) if r.startswith('[') and len(r) > 2 else []


def floats(txt):
    """6-digit floats of 'list[a,b]' (the plain evaluator's evalf)"""
    return [float(v) for v in re.findall(r'-?\d+\.?\d*(?:e-?\d+)?', txt)]


def check(binary, problems):
    """problems: [(problem text, tag)]; returns {problem: (verdict, reason, output of method 2)}"""
    m = {p: parse_steps(run(binary, ['-S', '-e', p], 1)) for p, _ in problems}
    m1 = {p: parse_steps(run(binary, ['-S', '-e', p], 0)) for p, _ in problems}
    raw = {p: run(binary, ['-S', '-e', p], 1) for p, _ in problems}
    kcons = {}
    fd, path = tempfile.mkstemp(suffix='.in', prefix='cscons_')
    os.close(fd)
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(p for p, _ in problems) + '\n')
    for line in run(binary, ['-k', '-p', '-f', path]).split('\n'):
        for p, _ in problems:
            if line.startswith(p + ' -> '):
                kcons[p] = line[len(p) + 4:].strip()
    os.unlink(path)
    # first round of the plain evaluator: the problem's roots, each line's roots
    need = []
    plan = {}
    for p, tag in problems:
        eqtxt = p[len('solve('):-1]
        sd = sides(eqtxt)
        h, meth, math, ans = m[p]
        plan[p] = dict(sd=sd)
        if tag != 'method' or sd is None:
            continue
        need.append('solve(%s,x)' % eqtxt)
        need.append('evalf(solve(%s,x))' % eqtxt)
        need.append('csolve(%s,x)' % eqtxt)
        eqs, facts = [], []
        for line in math:
            for part in split_top(line):
                if not part:
                    continue
                if re.search(r'(?<![a-z])x(?![a-z])', part) and '=' in part:
                    for e in expand_pm(part):
                        eqs.append(e)
                        need.append('csolve(%s,x)' % e)
                        need.append('solve(%s,x)' % e)
                        need.append('evalf(solve(%s,x))' % e)
                else:
                    facts.append(part)
        plan[p].update(eqs=eqs, facts=facts)
        for f in facts:
            if '<' in f:
                a, b = f.split('<')
                need.append('evalf((%s)<(%s))' % (a, b))
            elif '=' in f and sides(f):
                a, b = sides(f)
                need.append('normal((%s)-(%s))' % (a, b))
    R1 = evaluate(binary, need)
    # second round: substitute every root found into the problem
    need2 = []
    for p, tag in problems:
        pl = plan[p]
        if tag != 'method' or pl['sd'] is None:
            continue
        OL, OR = pl['sd']
        roots = []
        for e in pl['eqs']:
            r = R1.get('solve(%s,x)' % e, '')
            roots += [(e, v) for v in rootlist(r)]
        pl['roots'] = roots
        for e, v in roots:
            need2.append('normal(subst((%s)-(%s),x=%s))' % (OL, OR, v))
        croots = []
        for e in pl['eqs']:
            croots += [(e, v) for v in rootlist(R1.get('csolve(%s,x)' % e, ''))]
        pl['croots'] = croots
        for e, v in croots:
            need2.append('normal(subst((%s)-(%s),x=%s))' % (OL, OR, v))
        h, meth, math, ans = m[p]
        last = [part for part in split_top(math[-1]) if part.startswith('x=')] if math else []
        pl['final'] = last
        for part in last:
            need2.append('normal(subst((%s)-(%s),x=%s))' % (OL, OR, part[2:]))
            need2.append('evalf(%s)' % part[2:])
        for v in split_top(kcons.get(p, '')):
            if v.startswith('x='):
                need2.append('evalf(%s)' % v[2:])
                need2.append('normal(subst((%s)-(%s),x=%s))' % (OL, OR, v[2:]))
    R2 = evaluate(binary, need2)
    out = {}
    for p, tag in problems:
        h, meth, math, ans = m[p]
        h1, meth1, math1, ans1 = m1[p]
        why = []
        has2 = any('completing the square' in x for x in meth)
        if tag == 'nomethod':
            if has2 or any('completing' in x for x in meth1):
                why.append('offers completing the square')
            out[p] = ('FAIL' if why else 'PASS', '; '.join(why), raw[p])
            continue
        if not has2 or not any('method 2 of 2' in x for x in meth):
            why.append('no method 2 of 2: completing the square header')
        if not any('method 1 of 2: quadratic formula' in x for x in meth1):
            why.append('no method 1 of 2 header in the first run')
        if ans != ans1:
            why.append('the two methods end differently: %s / %s' % (ans, ans1))
        pl = plan[p]
        if pl['sd'] is None:
            why.append('bad corpus line')
            out[p] = ('FAIL', '; '.join(why), raw[p])
            continue
        OL, OR = pl['sd']
        orig = R1.get('solve(%s,x)' % p[len('solve('):-1], '')
        n0 = len(rootlist(orig))
        o_f = sorted(set(round(v, 4) for v in floats(R1.get('evalf(solve(%s,x))' % p[len('solve('):-1], ''))))
        # lines: the same real roots
        for e in pl['eqs']:
            pass
        sets = {}
        for e, v in pl['roots']:
            sets.setdefault(e, []).append(v)
        nc = len(rootlist(R1.get('csolve(%s,x)' % p[len('solve('):-1], '')))
        neg = next((i for i, l in enumerate(math) if '<' in l and not re.search(r'(?<![a-z])x(?![a-z])', l)), None)
        for li, line in enumerate(math):
            parts = [x for x in split_top(line) if x]
            if n0 == 0 and neg is not None and li > neg: # (complex: each equation's csolve roots satisfy the problem, as many)
                for part in parts:
                    if re.search(r'(?<![a-z])x(?![a-z])', part) and '=' in part:
                        for e in expand_pm(part):
                            cr = [v for e2, v in pl['croots'] if e2 == e]
                            if any(R2.get('normal(subst((%s)-(%s),x=%s))' % (OL, OR, v)) != '0' for v in cr):
                                why.append('complex line not equivalent: ' + e)
                        if len(set(v for e2, v in pl['croots'] if e2 in expand_pm(part))) != nc and ',' not in line:
                            why.append('complex line %s: %d solutions, the problem has %d' % (part, len(set(v for e2, v in pl['croots'] if e2 in expand_pm(part))), nc))
                continue
            union = set()
            hasx = False
            for part in parts:
                if re.search(r'(?<![a-z])x(?![a-z])', part) and '=' in part:
                    hasx = True
                    for e in expand_pm(part):
                        r = R1.get('evalf(solve(%s,x))' % e, '')
                        union |= set(round(v, 4) for v in floats(r))
            if hasx and sorted(union) != o_f:
                why.append('line not equivalent: %s (roots %s, problem %s)' % (line, sorted(union), o_f))
        for e, v in pl['roots']:
            if R2.get('normal(subst((%s)-(%s),x=%s))' % (OL, OR, v)) != '0':
                why.append('a root of "%s" does not satisfy the problem: %s' % (e, v))
        for f in pl['facts']:
            if '<' in f:
                a, b = f.split('<')
                if R1.get('evalf((%s)<(%s))' % (a, b)) != 'true':
                    why.append('false fact: ' + f)
            elif '=' in f and sides(f):
                a, b = sides(f)
                if R1.get('normal((%s)-(%s))' % (a, b)) != '0':
                    why.append('false fact: ' + f)
        # the end: the console's answer
        con = kcons.get(p, '')
        if n0 == 0:
            if not any('<' in f for f in pl['facts']):
                why.append('no real root: no line says the right side is negative')
            cv = [v[2:] for v in split_top(con) if v.startswith('x=')]
            if len(cv) != nc or any(R2.get('normal(subst((%s)-(%s),x=%s))' % (OL, OR, v)) != '0' for v in cv):
                why.append("console: %s, not the problem's %d complex solutions" % (con, nc))
            fin = pl['final']
            if len(fin) != nc or any(R2.get('normal(subst((%s)-(%s),x=%s))' % (OL, OR, part[2:])) != '0' for part in fin):
                why.append('no real root: the last line must give the %d complex solutions' % nc)
        else:
            fin = pl['final']
            if len(fin) != n0:
                why.append('%d final roots, the problem has %d' % (len(fin), n0))
            fv = []
            for part in fin:
                if R2.get('normal(subst((%s)-(%s),x=%s))' % (OL, OR, part[2:])) != '0':
                    why.append('final root does not satisfy: ' + part)
                fv += floats(R2.get('evalf(%s)' % part[2:], ''))
            cv = []
            for v in split_top(con):
                if v.startswith('x='):
                    cv += floats(R2.get('evalf(%s)' % v[2:], ''))
            if sorted(round(v, 4) for v in fv) != sorted(round(v, 4) for v in cv):
                why.append('final roots %s differ from the console %s' % (fv, con))
            if con and ans and floats(' '.join(re.findall(r'-?\d+\.?\d*', ans))) is None:
                pass
        out[p] = ('FAIL' if why else 'PASS', '; '.join(why), raw[p])
    return out


def main(argv):
    args = [a for a in argv[1:] if not a.startswith('-')]
    quiet = '-q' in argv
    gold = None
    if '--golden' in argv:
        i = argv.index('--golden')
        gold = argv[i + 1]
        args = [a for a in args if a != gold]
    if len(args) != 2:
        print(__doc__)
        return 2
    binary, corpus = args
    problems = []
    for line in open(corpus, encoding='utf-8'):
        line = line.rstrip('\n').rstrip('\r')
        if not line.strip() or line.lstrip().startswith('#'):
            continue
        t = re.search(r'#\s*expect:\s*(\w+)', line)
        prob = line.split('#')[0].strip()
        if not re.match(r'^solve\(.*\)$', prob) or not t or t.group(1) not in ('method', 'nomethod'):
            print('FAIL  malformed corpus line: ' + line)
            return 1
        problems.append((prob, t.group(1)))
    res = check(binary, problems)
    fails = 0
    gtext = []
    for p, tag in problems:
        v, why, raw = res[p]
        if v == 'FAIL':
            fails += 1
        if v == 'FAIL' or not quiet:
            print('%s  %s%s' % (v, p, '  [%s]' % why if why else ''))
        gtext.append(re.sub(r', [0-9.]+ ms\]', ']', raw).rstrip('\n'))
    mm = sum(1 for p, t in problems if t == 'method')
    print('%d problems: %d pass, %d fail (%d with the method, %d without)' % (len(problems), len(problems) - fails, fails, mm, len(problems) - mm))
    if gold:
        text = '\n'.join(gtext) + '\n'
        if '--regen' in argv or not os.path.exists(gold):
            open(gold, 'w', encoding='utf-8', newline='\n').write(text)
            print('wrote ' + gold)
        elif open(gold, encoding='utf-8', newline='').read().replace('\r', '') != text:
            print('FAIL  golden differs: ' + gold)
            fails += 1
        else:
            print('PASS  golden identical: ' + gold)
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
