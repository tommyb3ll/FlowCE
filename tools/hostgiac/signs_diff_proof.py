#!/usr/bin/env python3
"""Proof that the answer-signs change to the goldens is only the sign line.
usage: signs_diff_proof.py <git revision of the old goldens>                    (run in the repository root)
       signs_diff_proof.py --bins <old binary> <new binary> <corpus> [...]     (the corpora: no goldens to compare)
Goldens: every tracked tests/host golden file (factor, s7, opt) at the revision against the working tree. A file
identical byte for byte is "identical". Otherwise each "== problem   [...]" block, old and new, is normalized:
its "Write it with the answer's signs:" line removed, the left side of its "Check: multiply the factors:" line
(the product) replaced by P, the step count in its header reduced by the lines removed; the normalized blocks
must be equal, and the problems must be the same. A file whose differing blocks are not all explained, or that
is not made of "== " blocks, is an unexplained difference.
--bins: each corpus problem's -S output (times stripped) from both binaries, compared the same way; counts per
corpus how many changed, and classifies each added sign line: (a) the leading sign is the same on both sides
(an even number of factors negated), (c) a minus appears or disappears (an odd number negated, the -1 moved).
Prints "N problems, M unexplained differences" last; exit status 1 if M > 0."""
import re, subprocess, sys

SIGN = "  Write it with the answer's signs:  "
CHECK = '  Check: multiply the factors:  '


def blocks(text):
    out, cur, order = {}, None, []
    for line in text.replace('\r\n', '\n').split('\n'):
        if line.startswith('#'):
            continue
        if line.startswith('== '):
            cur = line.split('   [')[0]
            out[cur] = [line]
            order.append(cur)
        elif cur is not None and line != '':
            out[cur].append(line)
    return out, order


def norm(b):
    """(normalized block, its sign line or None)"""
    sign = [l for l in b if l.startswith(SIGN)]
    rest = [l for l in b[1:] if not l.startswith(SIGN)]
    rest = [CHECK + 'P=(' + l.rsplit('=(', 1)[1] if l.startswith(CHECK) and '=(' in l else l for l in rest]
    h = b[0]
    m = re.match(r'^(.*\[ok, )(\d+)( steps.*)$', h)
    if m and sign:
        h = m.group(1) + str(int(m.group(2)) - len(sign)) + m.group(3)
    return [h] + rest, (sign[0][len(SIGN):] if sign else None)


def kind(sign):
    l, r = sign.split('=', 1)  # (the first "=": the product's side has none)
    return 'a' if l.startswith('-') == r.startswith('-') else 'c'


def compare(old, new, name, stats):
    """number of unexplained differences between two -S texts"""
    if old == new:
        return 0
    bo, oo = blocks(old)
    bn, on = blocks(new)
    if not oo or oo != on:
        print('%s: UNEXPLAINED (not the same "== " blocks)' % name)
        return 1
    bad = 0
    for p in oo:
        if bo[p] == bn[p]:
            continue
        no, so = norm(bo[p])
        nn, sn = norm(bn[p])
        if no != nn:
            bad += 1
            print('%s: UNEXPLAINED %s' % (name, p))
            continue
        if so is None and sn is not None:
            stats['added'][kind(sn)] += 1
            stats['examples'].append('%s  %s' % (p[3:], sn))
        elif so is not None and sn is not None:
            stats['rewritten'].append('%s  %s  ->  %s' % (p[3:], so, sn))
        elif so is not None:
            stats['removed'].append(p[3:])
        else:
            stats['checkonly'].append(p[3:])
        stats['changed'] += 1
    return bad


def new_stats():
    return dict(added=dict(a=0, c=0), rewritten=[], removed=[], checkonly=[], examples=[], changed=0)


def report(name, st, n):
    print('%s: %d problems, %d changed (sign line added: %d (a) even, %d (c) minus moved; rewritten %d, removed %d, check only %d)' %
          (name, n, st['changed'], st['added']['a'], st['added']['c'], len(st['rewritten']), len(st['removed']), len(st['checkonly'])))
    for x in st['rewritten']:
        print('    rewritten: ' + x)
    for x in st['removed'] + st['checkonly']:
        print('    other: ' + x)


def goldens(rev):
    files = [f for f in subprocess.run(['git', 'ls-files', 'tests/host'], capture_output=True, check=True).stdout.decode().split('\n')
             if f.endswith('.txt') and ('golden' in f)]
    bad = total = 0
    allst = new_stats()
    for f in files:
        old = subprocess.run(['git', 'show', '%s:%s' % (rev, f)], capture_output=True).stdout.decode('utf-8', 'replace').replace('\r\n', '\n')
        new = open(f, encoding='utf-8', errors='replace').read().replace('\r\n', '\n')
        if old == new:
            print('%s: identical' % f)
            continue
        st = new_stats()
        b = compare(old, new, f, st)
        bad += b
        n = len(blocks(new)[1])
        total += n
        report(f, st, n)
        for k in ('a', 'c'):
            allst['added'][k] += st['added'][k]
        allst['changed'] += st['changed']
    print('goldens: %d changed problems (sign line added: %d (a), %d (c)), %d unexplained differences' %
          (allst['changed'], allst['added']['a'], allst['added']['c'], bad))
    return bad


def run(binary, prob):
    p = subprocess.run([binary, '-S', '-e', prob], capture_output=True, timeout=120)
    return re.sub(r', [0-9.]+ ms\]', ']', p.stdout.decode('utf-8', 'replace').replace('\r\n', '\n'))


def corpora(old, new, files):
    from concurrent.futures import ThreadPoolExecutor
    bad = tot = 0
    for f in files:
        probs = []
        for line in open(f, encoding='utf-8', errors='replace'):
            line = line.split('#')[0].strip()
            if line:
                probs.append(line)
        with ThreadPoolExecutor(8) as ex:
            o = list(ex.map(lambda p: run(old, p), probs))
            n = list(ex.map(lambda p: run(new, p), probs))
        st = new_stats()
        bad += compare(''.join(o), ''.join(n), f, st)
        tot += st['changed']
        report(f, st, len(probs))
        for x in st['examples']:
            print('    ' + x)
    print('corpora: %d changed problems, %d unexplained differences' % (tot, bad))
    return bad


def main(a):
    if len(a) >= 4 and a[0] == '--bins':
        return 1 if corpora(a[1], a[2], a[3:]) else 0
    if len(a) == 1:
        return 1 if goldens(a[0]) else 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
