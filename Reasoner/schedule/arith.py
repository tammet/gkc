#!/usr/bin/env python3
# Writes the rows of numeric instantiation into Reasoner/schedule/order.tsv.
# Run it after cut.py and before single.py and gen.py. It can run again: it
# first removes the rows and marks it wrote before.
#
# Use: python3 Reasoner/schedule/arith.py
#
# In every block of every list (Tanel 2026-12-13), with the original rows
# r1, r2, r3, ... (r1 and r2 the covering rows that cut.py puts first):
#   r1, r2, r1arith, r2arith, r3, r4, r5arith, r6, r7, r8arith, ...
# - r1arith and r2arith are new rows: copies of r1 and r2 with the condition
#   numarith and the add-key ai2 ("arith_instantiation": 2);
# - r5, r8, r11, ... get the add-key nai2: "arith_instantiation": 2 only when
#   the fact numarith holds, else the row is as before.
# numarith: the input has a number with an arithmetic function or predicate or
# with equality, or the key arith is on (Doc/ARITHMETIC_INSTANTIATION.md).
# A covering row of an AVATAR run ("avatar":1) gets no copy (Tanel 2026-12-13):
# AVATAR turns numeric instantiation off, so with a TPTP proof print the copy
# would repeat the search of its original.
import collections, os

HERE = os.path.dirname(os.path.abspath(__file__))
COVER = 2   # the copies are made of the first COVER rows
FIRST, STEP = 5, 3   # the rows with nai2: positions 5, 8, 11, ... of the original rows

def strip(adds, code):
  a = [x for x in adds.split(',') if x not in ('-', code)]
  return ','.join(a) if a else '-'

def add(adds, code):
  a = [x for x in adds.split(',') if x != '-']
  return ','.join(a + [code])

def avatar_runs():
  # the runs of runs.tsv (name TAB strategy text) with "avatar":1
  out = set()
  for l in open(os.path.join(HERE, 'runs.tsv')):
    f = l.rstrip('\n').split('\t')
    if len(f) > 1 and '"avatar":1' in f[1]: out.add(f[0])
  return out

def main():
  avatar = avatar_runs()
  lines = open(os.path.join(HERE, 'order.tsv')).read().rstrip('\n').split('\n')
  hdr, rows = lines[0], [l.split('\t') for l in lines[1:]]
  blocks = collections.OrderedDict()
  for r in rows:
    if 'numarith' in r[6].split(): continue   # a copy written before
    r[8] = strip(r[8], 'nai2')
    blocks.setdefault((r[0], r[1], r[2]), []).append(r)
  out = []; ncopy = nmark = nskip = 0
  for key, rs in blocks.items():
    seq = []
    for i, r in enumerate(rs):
      p = i + 1
      if p >= FIRST and (p - FIRST) % STEP == 0:
        r[8] = add(r[8], 'nai2'); nmark += 1
      seq.append(r)
      if p == min(COVER, len(rs)):
        for src in rs[:COVER]:
          if src[4] in avatar:
            nskip += 1; continue
          c = list(src)
          c[6] = 'numarith' if c[6] == '-' else c[6] + ' numarith'
          c[8] = add(c[8], 'ai2')
          c[10] = '-'; c[11] = 'strong'
          seq.append(c); ncopy += 1
    for i, r in enumerate(seq):
      r[3] = str(i + 1); out.append(r)
  with open(os.path.join(HERE, 'order.tsv'), 'w') as f:
    f.write(hdr + '\n')
    for r in out: f.write('\t'.join(r) + '\n')
  print('order.tsv: %d copied rows (ai2), %d AVATAR rows not copied, %d marked rows (nai2) in %d blocks' % (ncopy, nskip, nmark, len(blocks)))

if __name__ == '__main__':
  main()
