# SPDX-License-Identifier: LGPL-2.1-or-later
"""Two dumps of the driver compared, libmusicbrainz5's (of the XML) and
libmusicbz's (of the JSON), as values by path, the differences counted by
kind:
  different  both have a value, not the same
  mb5 only   libmusicbrainz5 has a value, libmusicbz none
  mbz only   libmusicbz has a value, libmusicbrainz5 none

    classify.py MB5_DUMP MBZ_DUMP [EXAMPLES]
    classify.py --check MB5_DUMP MBZ_DUMP

--check fails on any difference but those the JSON makes (README.md):
a list's count, which the XML has as an attribute or not at all
(libmusicbrainz5's 0), and libmusicbz the size of; and the ratings of
entities within others, which the JSON leaves out. libmusicbz having a
value libmusicbrainz5 has not is what the XML leaves out (a track's
title the same as its recording's, a credit's name the same as its
artist's) and is not a difference either.
"""
import re, sys, collections
def parse(path):
    vals = {}; stack = []
    for line in open(path, encoding='utf-8', errors='replace'):
        line = line.rstrip('\n')
        if line.startswith('result'):
            vals['result'] = line; continue
        depth = (len(line) - len(line.lstrip(' '))) // 2
        text = line.strip()
        del stack[depth:]
        m = re.match(r'^(\[\d+\]|[@\w:-]+(?: = )?)(.*)$', text)
        if text.startswith('size '):
            vals['/'.join(stack + ['#size'])] = text; continue
        if text.startswith('@'):
            k, v = text.split(' = ', 1); vals['/'.join(stack + [k])] = v; continue
        if text.startswith('['):
            stack.append(text); vals['/'.join(stack)] = '<item>'; continue
        k, _, v = text.partition(':')
        v = v.strip()
        if v == '':
            stack.append(k); vals['/'.join(stack)] = '<obj>'
        else:
            vals['/'.join(stack + [k])] = v
    return vals
check = sys.argv[1] == '--check'
if check:
    del sys.argv[1]
a, b = parse(sys.argv[1]), parse(sys.argv[2])
empty = {'""', '0', '0.00'}
kinds = collections.defaultdict(list)
for k in sorted(set(a) | set(b)):
    va, vb = a.get(k), b.get(k)
    if va == vb: continue
    gen = re.sub(r'\[\d+\]', '[]', k)
    if va is None or va in empty: kinds['mbz only'].append((gen, va, vb))
    elif vb is None or vb in empty: kinds['mb5 only'].append((gen, va, vb))
    else: kinds['different'].append((gen, va, vb))
def allowed(kind, gen, va, vb):
    if kind == 'mbz only':
        return True
    if kind == 'different' and gen.endswith('#size'):
        ma = re.match(r'size (\d+) count (\d+) offset (\d+)', va)
        mb = re.match(r'size (\d+) count (\d+) offset (\d+)', vb)
        # The same items; the count none (0) or a total the JSON lacks.
        return (ma and mb and ma.group(1) == mb.group(1)
                and ma.group(3) == mb.group(3) and mb.group(2) == mb.group(1)
                and (ma.group(2) == '0'
                     or int(ma.group(2)) > int(ma.group(1))))
    return kind == 'mb5 only' and re.search(r'/rating(/|$)', gen) is not None
if check:
    bad = [(kind, g, va, vb) for kind in kinds for g, va, vb in kinds[kind]
           if not allowed(kind, g, va, vb)]
    for kind, g, va, vb in bad[:40]:
        print('%s: %s   mb5=%s mbz=%s' % (kind, g, va, vb))
    sys.exit(1 if bad else 0)
for kind in ('different', 'mb5 only', 'mbz only'):
    c = collections.Counter(g for g, _, _ in kinds[kind])
    print('== %s: %d' % (kind, len(kinds[kind])))
    ex = {}
    for g, va, vb in kinds[kind]: ex.setdefault(g, (va, vb))
    for g, n in c.most_common(int(sys.argv[3]) if len(sys.argv) > 3 else 15):
        print('  %4d %s   mb5=%s mbz=%s' % (n, g[-110:], ex[g][0], ex[g][1]))
