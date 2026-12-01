#!/usr/bin/env python3
"""Proof that the alg2-steps change to the factoring goldens is only the new lines.
usage: golden_diff_proof.py <git revision of the old goldens> [KIND ...] [--render BINARY]   (run in the repository root)
KIND: the kinds of added step lines to remove from the new goldens: check, soap, qform (the default: the
alg2-steps change) and/or why (the method-choice change: the "3 terms, a = 1: two numbers" lines, the reason a
method is used, and "Common factor in every term"). Name only the kinds the old revision does not have (a base
that has the check lines: `golden_diff_proof.py <base> why`).
--render BINARY: also tests/host/opt/golden/render.txt (one block per problem: "problem  N stops; answer A" and
the SHA-1 of every screen). Blocks must be the same except for the factor(...) problems that got reason lines:
same answer, the stops grew by exactly the number of reason lines in BINARY -S output of that problem.
Without --render, render.txt is not looked at here (tests/host/opt/run_golden.sh shows it).
For every problem of every golden except callers and todo_multivar: the new block, with its
"Check: multiply the factors", "SOAP:" and "Quadratic form:" step lines removed and the step count in
its header reduced by their number, must equal the old block byte for byte. callers.txt must be
identical as a whole. Prints "N problems, M unexplained differences" (and the checks' counts)."""
import re, subprocess, sys, glob, os

KINDS = {'check': ('  Check: multiply the factors:',), 'soap': ('  SOAP: Same, Opposite, Always Positive:',), 'qform': ('  Quadratic form: substitute u:',),
         'why': ('  2 terms: squares, subtracted:', '  2 terms: cubes, added:', '  2 terms: cubes, subtracted:', '  3 terms: ends squares, middle 2ab:',
                 '  3 terms, a = 1: two numbers:', '  3 terms, a not 1: ac method:', '  4 terms: grouping:', '  Common factor in every term:')}
NEW = ()


def blocks(text):
    out, cur = {}, None
    for line in text.split('\n'):
        if line.startswith('#'):
            continue
        if line.startswith('== '):
            cur = line.split('   [')[0]
            out[cur] = [line]
        elif cur is not None and line != '':
            out[cur].append(line)
    return out


def old_text(rev, path):
    return subprocess.run(['git', 'show', '%s:%s' % (rev, path)], capture_output=True, check=True).stdout.decode('utf-8').replace('\r\n', '\n')


def render_blocks(text):
    out, cur = {}, None
    for line in text.replace(chr(13) + chr(10), chr(10)).split(chr(10)):
        if line.startswith('  '):
            out[cur].append(line)
        elif line:
            cur = line.split('  ')[0]
            out[cur] = [line]
    return out


def render_proof(rev, binary):
    path = 'tests/host/opt/golden/render.txt'
    old, new = render_blocks(old_text(rev, path)), render_blocks(open(path, encoding='utf-8', newline='').read())
    if list(old) != list(new):
        print('render.txt: the problems differ')
        return 1
    bad = changed = 0
    for p in old:
        if old[p] == new[p]:
            continue
        changed += 1
        mo = re.match(r'^.*  (\d+) stops; answer (.*)$', old[p][0])
        mn = re.match(r'^.*  (\d+) stops; answer (.*)$', new[p][0])
        out = subprocess.run([binary, '-S', '-e', p], capture_output=True).stdout.decode('utf-8', 'replace')
        k = sum(l.startswith(t) for l in out.split(chr(10)) for t in KINDS['why'])
        ok = p.startswith('factor(') and mo and mn and mo.group(2) == mn.group(2) and int(mn.group(1)) - int(mo.group(1)) == k and k > 0
        print('render.txt %s: stops %s -> %s, %d reason lines: %s' % (p, mo and mo.group(1), mn and mn.group(1), k, 'explained' if ok else 'UNEXPLAINED'))
        bad += not ok
    print('render.txt: %d problems, %d changed, %d unexplained' % (len(old), changed, bad))
    return 1 if bad else 0


def main(rev, kinds, binary):
    global NEW
    NEW = tuple(t for k in kinds for t in KINDS[k])
    n = bad = 0
    removed = dict.fromkeys(NEW, 0)
    for path in sorted(glob.glob('tests/host/factor/golden/*.txt')):
        name = os.path.basename(path)[:-4]
        new = open(path, encoding='utf-8', newline='').read().replace('\r\n', '\n')
        try:
            old = old_text(rev, path.replace(chr(92), '/'))
        except subprocess.CalledProcessError:
            print('%s: new golden, not in %s (not compared)' % (name, rev))
            continue
        if name == 'callers':
            same = new == old
            print('callers: %s' % ('byte-identical' if same else 'DIFFERENT'))
            bad += not same
            continue
        if name == 'todo_multivar':
            continue
        bo, bn = blocks(old), blocks(new)
        if list(bo) != list(bn):
            print('%s: the problems differ' % name)
            bad += 1
            continue
        for p in bo:
            n += 1
            nb = [bn[p][0]] + [l for l in bn[p][1:] if not l.startswith(NEW)] if NEW else list(bn[p])
            k = len(bn[p]) - len(nb)
            for l in bn[p][1:]:
                for t in NEW:
                    removed[t] += l.startswith(t)
            m = re.match(r'^(.*\[ok, )(\d+)( steps.*)$', nb[0])
            if m:
                nb[0] = m.group(1) + str(int(m.group(2)) - k) + m.group(3)
            if nb != bo[p]:
                bad += 1
                print('UNEXPLAINED %s: %s' % (name, p))
    print('%d problems, %d unexplained differences' % (n, bad))
    print('lines removed: ' + ', '.join('%s %d' % (t.strip()[:-1], c) for t, c in removed.items()))
    if binary:
        bad += render_proof(rev, binary)
    return 1 if bad else 0


a = sys.argv[1:]
binary = a[a.index('--render') + 1] if '--render' in a else None
if binary:
    del a[a.index('--render'):a.index('--render') + 2]
kinds = [x for x in a[1:]] or ['check', 'soap', 'qform']
if any(k not in KINDS for k in kinds):
    sys.exit('kinds: ' + ' '.join(KINDS))
sys.exit(main(a[0] if a else 'HEAD', kinds, binary))
