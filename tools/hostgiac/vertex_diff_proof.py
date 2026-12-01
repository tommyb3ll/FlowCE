#!/usr/bin/env python3
"""Proof that the vertex-transform change to the goldens is only the new lines.
usage: vertex_diff_proof.py [git revision of the old goldens]   (run in the repository root; default b9ef9ea)
 1. tests/host/s7/golden_vertex.txt and golden_degree.txt: each problem's block with the new step lines
    (the value of a, the transformations, degree's two steps) removed and the step count in its header
    reduced by their number equals the block of golden_*_before.txt (made by the binary of the commit
    before the change, same corpus), byte for byte.
 2. tests/host/opt/golden/steps_misc.txt (canonical_form problems among others): the same, against the
    old golden of the given revision, every block of every problem.
 3. tests/host/opt/golden/render.txt: every entry but canonical_form's is identical to the old one;
    canonical_form's entries are listed (all their image hashes change: the page's step counter does).
Prints counts and "0 unexplained differences"; exit status 1 on any difference."""
import os, re, shutil, subprocess, sys

GIT = os.environ.get('GIT') or shutil.which('git') or 'C:/Program Files/Git/cmd/git.exe'

NEW = ('  The value of a:', '  Vertical stretch:', '  Vertical compression:', '  Opens up:',
       '  Reflect over the x-axis: opens down:', '  Shift left:', '  Shift right:', '  Shift up:', '  Shift down:',
       '  Standard form:', '  Highest power: the degree:')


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


def git_show(rev, path):
    return subprocess.run([GIT, 'show', '%s:%s' % (rev, path)], capture_output=True, check=True).stdout.decode('utf-8').replace('\r\n', '\n')


def read(path):
    return open(path, encoding='utf-8', newline='').read().replace('\r\n', '\n')


def compare(old, new, label):
    bo, bn = blocks(old), blocks(new)
    n = bad = 0
    removed = 0
    if list(bo) != list(bn):
        print('%s: the problems differ' % label)
        return 1, 1, 0
    for p in bo:
        n += 1
        nb = [bn[p][0]] + [l for l in bn[p][1:] if not l.startswith(NEW)]
        k = len(bn[p]) - len(nb)
        removed += k
        m = re.match(r'^(.*\[)(ok|NO STEPS)(, )(\d+)( steps.*)$', nb[0])
        if m:
            c = int(m.group(4)) - k
            nb[0] = m.group(1) + ('ok' if c else 'NO STEPS') + m.group(3) + str(c) + m.group(5)
        if nb != bo[p]:
            bad += 1
            print('UNEXPLAINED %s: %s' % (label, p))
    return n, bad, removed


def render_blocks(text):
    out, cur = {}, None
    for line in text.split('\n'):
        if line and not line.startswith(' ') and not line.startswith('#'):
            cur = line.split('  ')[0]
            out[cur] = [line]
        elif cur and line:
            out[cur].append(line)
    return out


def main(rev):
    tot = bad = 0
    for name in ('vertex', 'degree'):
        n, b, r = compare(read('tests/host/s7/golden_%s_before.txt' % name), read('tests/host/s7/golden_%s.txt' % name), name)
        print('corpus %s: %d problems, %d unexplained differences, %d new lines removed' % (name, n, b, r))
        tot += n; bad += b
    n, b, r = compare(git_show(rev, 'tests/host/opt/golden/steps_misc.txt'), read('tests/host/opt/golden/steps_misc.txt'), 'steps_misc')
    print('steps_misc: %d problems, %d unexplained differences, %d new lines removed' % (n, b, r))
    tot += n; bad += b
    ro, rn = render_blocks(git_show(rev, 'tests/host/opt/golden/render.txt')), render_blocks(read('tests/host/opt/golden/render.txt'))
    same = [k for k in ro if not k.startswith('canonical_form(') and ro[k] == rn.get(k)]
    diff = [k for k in ro if k.startswith('canonical_form(')]
    other = [k for k in ro if not k.startswith('canonical_form(') and ro[k] != rn.get(k)]
    print('render: %d entries identical, %d canonical_form entries changed (%s), %d other entries differ' % (len(same), len(diff), ', '.join(diff), len(other)))
    if list(ro) != list(rn):
        bad += 1
    bad += len(other)
    print('%d problems, %d unexplained differences' % (tot, bad))
    return 1 if bad else 0


sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else 'b9ef9ea'))
