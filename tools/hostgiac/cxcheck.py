#!/usr/bin/env python3
"""Checker for the steps of arithmetic with i (src/steps.cc, section "arithmetic with i").

It does not trust the step text because the engine printed it: every expression of every line is
evaluated by the host binary's plain evaluator (-p -f, giac's own complex arithmetic), never by
steps.cc, and compared with what it must be equal to.

usage: cxcheck.py <binary> <corpus> [more ...] [-j N]
       cxcheck.py --selftest <binary> <dir>
corpus: one problem per line (# comments and blank lines skipped), typed as on the calculator (3i(2-5i)),
  an optional "  # expect: steps|nosteps" (default steps). Each problem runs as `<binary> -S -e "<problem>"`.
For a problem that must have steps:
  * the console's value V0 comes from `<binary> -k -p` (the answer path), the line "FlowCE answer" must equal it;
  * every line "Title:  A=B=C" or "= A=B=C" is split at its top-level "=": each piece is a complex expression;
  * a line at the top level: all its pieces equal its first piece (a product chain's lines are about partial
    products); when every top-level line has the same left side, that side equals the console value;
  * a "Compute:  X" heading (a part): the lines below it agree with their first piece, and the last piece of
    the last of them equals X; a heading has no "=";
  * the last top-level line: its last piece equals the console answer and is simplified: no i^k, conj(,
    abs(, sqrt of a negative number, no division by a bottom with i;
  * at least one line at the top level; the chain has steps (not "NO STEPS").
For a problem that must have none: the output says NO STEPS.
Output: PASS|FAIL problem [reason], a summary line and a line of what was verified. Exit 1 on any FAIL.
--selftest: <dir>/*.txt are saved -S outputs ("# selftest: pass" or "# selftest: fail <reason>" first, then
  the problem as "# problem: ..."); they go through the same checks and must be flagged exactly as declared.
"""
import os, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

TIMEOUT = 60
STATS = dict(lines=0, pieces=0, parts=0, finals=0, nosteps=0)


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


def split_top_eq(s):
    cuts = [-1] + toplevel(s, '=') + [len(s)]
    return [s[a + 1:b].strip() for a, b in zip(cuts, cuts[1:])]


def run(binary, args, timeout=TIMEOUT):
    p = subprocess.run([binary] + args, capture_output=True, timeout=timeout, cwd=tempfile.gettempdir())
    return p.stdout.decode('utf-8', 'replace')


def evaluate(binary, exprs):
    """{index: result text}: giac's plain evaluator, one process for all"""
    if not exprs:
        return {}
    fd, path = tempfile.mkstemp(suffix='.in', prefix='cxcheck_')
    os.close(fd)
    try:
        with open(path, 'w', encoding='utf-8', newline='\n') as f:
            f.write('\n'.join(exprs) + '\n')
        out = run(binary, ['-p', '-f', path], TIMEOUT * 4).split('\n')
    finally:
        os.unlink(path)
    res, k = {}, 0
    for line in out:
        line = line.rstrip('\r')
        if k < len(exprs) and line.startswith(exprs[k] + ' -> '):
            res[k] = line[len(exprs[k]) + 4:].strip()
            k += 1
    return res


HEAD = re.compile(r'^== (.*?)   \[(ok|NO STEPS), (\d+) steps')
LINE = re.compile(r'^( *)(?:(.+?):  |= )(.*)$')
ANS = re.compile(r'^   FlowCE answer: (.*?)(?:  ~ .*)?$')
UNSIMPLE = re.compile(r'i\^|conj\(|abs\(|sqrt\(-')


def bottom_has_i(s):
    """a division whose bottom has i (the bottom is a parenthesized group or a plain token)"""
    for m in re.finditer('/', s):
        t, d, j = s[m.end():], 0, 0
        if t.startswith('('):
            while j < len(t):
                d += (t[j] == '(') - (t[j] == ')')
                j += 1
                if d == 0:
                    break
            bottom = t[:j]
        else:
            bottom = re.match(r'[A-Za-z0-9_.]*', t).group(0)
        if re.search(r'\bi\b', bottom):
            return True
    return False


def parse(text):
    """(problem, ok, [(depth, title, body)], answer) of one -S output"""
    lines = text.rstrip('\n').split('\n')
    m = HEAD.match(lines[0])
    if not m:
        return None
    steps, ans = [], None
    for ln in lines[1:]:
        a = ANS.match(ln)
        if a:
            ans = a.group(1).strip()
            continue
        m2 = LINE.match(ln)
        if m2:
            steps.append((len(m2.group(1)), m2.group(2), m2.group(3)))
    return m.group(1), m.group(2) == 'ok', steps, ans


def build_checks(prob, steps, ans, v0):
    """[(description, expression that must evaluate to 0)] and structural errors"""
    checks, errors = [], []
    if not steps:
        return checks, ['ok but no step lines']
    base = min(d for d, _, _ in steps)
    heading = {}          # depth -> expression of the last "Compute" heading
    lefts = set()         # the left sides of the lines at the top level
    blocks = []           # [the part's expression, the last piece worked out for it]
    last = None
    depth0 = 0
    for k, (d, title, body) in enumerate(steps):
        pieces = split_top_eq(body)
        STATS['lines'] += 1
        if title == 'Compute':
            if len(pieces) != 1:
                errors.append('line %d: a Compute heading with "="' % (k + 1))
            heading[d + 4] = len(blocks)
            blocks.append([body.strip(), None])
            STATS['parts'] += 1
            continue
        if any(not p for p in pieces):
            errors.append('line %d: empty piece in "%s"' % (k + 1, body))
            continue
        if d == base:
            ref = pieces[0]   # (a product chain's lines are about partial products: the lines agree with their own left side)
            depth0 += 1
            last = (k, pieces)
            lefts.add(pieces[0])
        else:
            ref = pieces[0]
            if heading.get(d) is None:
                errors.append('line %d: a deeper line without a Compute heading above' % (k + 1))
                continue
            blocks[heading[d]][1] = pieces[-1]
        for p in pieces:
            STATS['pieces'] += 1
            checks.append(('line %d: "%s"' % (k + 1, p), 'normal((%s)-(%s))' % (p, ref)))
    for expr, lastp in blocks:   # a part's lines end at its value
        if lastp:
            checks.append(('the part "%s" and its last line "%s"' % (expr, lastp), 'normal((%s)-(%s))' % (lastp, expr)))
    if not depth0:
        errors.append('no line at the top level')
    elif len(lefts) == 1:
        checks.append(('the left side "%s" and the console value' % next(iter(lefts)), 'normal((%s)-(%s))' % (next(iter(lefts)), v0)))
    if depth0 and last:
        lp = last[1][-1]
        STATS['finals'] += 1
        if UNSIMPLE.search(lp) or bottom_has_i(lp):
            errors.append('last line is not a+bi: "%s"' % lp)
        checks.append(('the last line "%s" and the answer' % lp, 'normal((%s)-(%s))' % (lp, ans)))
    return checks, errors


def v0_of(binary, prob):
    out = run(binary, ['-k', '-p', '-e', prob])
    for line in out.split('\n'):
        if line.startswith(prob + ' -> '):
            r = line[len(prob) + 4:]
            return re.sub(r'  ~ .*$', '', r).strip()
    return None


def check_problem(binary, prob, expect, text=None):
    """(verdict, reason, checks) for one problem; text: a saved -S output instead of running"""
    if text is None:
        text = run(binary, ['-S', '-e', prob])
    r = parse(text)
    if r is None:
        return 'FAIL', 'output not understood', []
    p, ok, steps, ans = r
    if expect == 'nosteps':
        return ('PASS', '', []) if not ok else ('FAIL', 'has steps, none expected', [])
    if not ok:
        return 'FAIL', 'NO STEPS', []
    v0 = v0_of(binary, prob)
    if v0 is None:
        return 'FAIL', 'no console value', []
    if ans is None or ans.replace(' ', '') != v0.replace(' ', ''):
        return 'FAIL', 'FlowCE answer "%s" is not the console value "%s"' % (ans, v0), []
    checks, errors = build_checks(prob, steps, ans, v0)
    if errors:
        return 'FAIL', '; '.join(errors), []
    return 'PASS', '', checks


def verdicts_exact(binary, jobs, items):
    with ThreadPoolExecutor(max_workers=jobs) as ex:
        res = list(ex.map(lambda it: check_problem(binary, it[0], it[1], it[2]), items))
    exprs = []
    for v, why, checks in res:
        exprs += [e for _, e in checks]
    vals = evaluate(binary, exprs)
    out, k = [], 0
    for v, why, checks in res:
        for desc, e in checks:
            got = vals.get(k)
            k += 1
            if v == 'PASS' and got != '0':
                v, why = 'FAIL', '%s is not equal (%s)' % (desc, got)
        out.append((v, why))
    return out


def read_corpus(path):
    items = []
    for ln in open(path, encoding='utf-8'):
        ln = ln.rstrip('\r\n')
        if not ln.strip() or ln.lstrip().startswith('#'):
            continue
        expect = 'steps'
        m = re.search(r'\s+#\s*expect:\s*(\w+)\s*$', ln)
        if m:
            expect = m.group(1)
            ln = ln[:m.start()]
        if expect not in ('steps', 'nosteps'):
            print('FAIL  %s [unknown tag %s]' % (ln, expect))
            sys.exit(1)
        items.append((ln.strip(), expect, None))
    return items


def selftest(binary, d):
    items, want = [], []
    for f in sorted(os.listdir(d)):
        if not f.endswith('.txt'):
            continue
        text = open(os.path.join(d, f), encoding='utf-8').read()
        head = text.split('\n')[0]
        prob = re.search(r'^# problem: (.*)$', text, re.M).group(1)
        body = '\n'.join(l for l in text.split('\n') if not l.startswith('# '))
        items.append((prob, 'steps', body))
        want.append((f, head))
    res = verdicts_exact(binary, 4, items)
    bad = 0
    for (f, head), (v, why) in zip(want, res):
        w = head.replace('# selftest:', '').strip()
        good = (w == 'pass' and v == 'PASS') or (w.startswith('fail') and v == 'FAIL')
        if w.startswith('fail ') and v == 'FAIL':
            good = all(t in why for t in w[5:].split('|'))
        print('%s  %s (%s%s)' % ('ok  ' if good else 'MISTAKE', f, v, ': ' + why if why else ''))
        bad += not good
    print('selftest: %d outputs, %d mistakes' % (len(res), bad))
    return 1 if bad else 0


def main(argv):
    if len(argv) >= 4 and argv[1] == '--selftest':
        return selftest(argv[2], argv[3])
    jobs, args, i = 8, [], 1
    while i < len(argv):
        if argv[i] == '-j':
            jobs = int(argv[i + 1]); i += 2
        else:
            args.append(argv[i]); i += 1
    if len(args) < 2:
        print(__doc__)
        return 2
    binary, items = args[0], []
    for c in args[1:]:
        items += read_corpus(c)
    res = verdicts_exact(binary, jobs, items)
    bad = 0
    for (prob, expect, _), (v, why) in zip(items, res):
        print('%s  %s%s' % (v, prob, '  [%s]' % why if why else ''))
        bad += v != 'PASS'
        STATS['nosteps'] += expect == 'nosteps'
    print('%d problems: %d pass, %d fail' % (len(items), len(items) - bad, bad))
    print('verified: %d lines, %d pieces evaluated by giac (%d Compute parts, %d final lines checked against the console answer), %d refused inputs' %
          (STATS['lines'], STATS['pieces'], STATS['parts'], STATS['finals'], STATS['nosteps']))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
