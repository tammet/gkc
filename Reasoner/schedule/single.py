#!/usr/bin/env python3
# Writes Reasoner/schedule/order_web.tsv, the lists for one process (the
# browser build, and the native build with -parallel 0 or 1), from order.tsv
# and moves.tsv. Run it after cut.py and before gen.py.
#
# Use: python3 Reasoner/schedule/single.py
#
# The lists for one process are the blocks of order.tsv with a few moves, so
# that the examples of logictools.org and of Examples/ get fast proofs:
#   - a row of the 0.1 s block (block 1) moves to another position in it;
#   - a row of the 1 s block (block 2) or of the 5 s block (block 3) moves
#     into the 0.1 s block, with its own limit of 1 s or 5 s. A moved 5 s row
#     gets the condition fact web: only the browser build runs it there.
# A row of moves.tsv names the row by division, size class, block, run,
# condition, add_keys and query_rule; these must name exactly one row of
# order.tsv (add_keys without nai2, which arith.py writes). to_position is the
# position in the new 0.1 s block, counted without the rows of the condition
# numarith (arith.py), so that it holds for the inputs without numbers. The
# moves apply in the order of moves.tsv. A moved row is strong.
import collections, os

HERE = os.path.dirname(os.path.abspath(__file__))
COLS = ['division', 'size', 'block', 'position', 'run', 'limit', 'condition', 'unless',
        'add_keys', 'query_rule', 'proofs', 'keep']
MOVES = ['division', 'size', 'block', 'run', 'condition', 'add_keys', 'query_rule', 'to_position', 'note']

def read(name):
  lines = open(os.path.join(HERE, name)).read().rstrip('\n').split('\n')
  return lines[0].split('\t'), [l.split('\t') for l in lines[1:] if l]

def main():
  hdr, rows = read('order.tsv')
  assert hdr == COLS, hdr
  mhdr, moves = read('moves.tsv')
  assert mhdr == MOVES, mhdr
  blocks = collections.OrderedDict()
  for r in rows: blocks.setdefault((r[0], r[1], r[2]), []).append(list(r))
  for m in moves:
    div, size, b, run, cond, adds, q, to, note = m
    src = blocks[(div, size, b)]
    def bare(a):
      x = [c for c in a.split(',') if c != 'nai2']
      return ','.join(x) if x else '-'
    hit = [r for r in src if (r[4], r[6], bare(r[8]), r[9]) == (run, cond, adds, q)]
    if len(hit) != 1: raise SystemExit('moves.tsv: %d rows match: %s' % (len(hit), '\t'.join(m)))
    r = hit[0]
    src.remove(r)
    if b in ('2', '3'):
      lim = 10 if b == '2' else 50
      r[5] = str(lim) if r[5] == 'B' else (str(5 * lim) if r[5] == '5B' else r[5])
      r[2] = '1'
      if b == '3': r[6] = 'web' if r[6] == '-' else 'web ' + r[6]
    elif b != '1': raise SystemExit('moves.tsv: only block 1, 2 or 3: ' + '\t'.join(m))
    r[11] = 'strong'
    dst = blocks[(div, size, '1')]
    # the index of the to-th row without the condition numarith
    seen, idx = 0, len(dst)
    for i, x in enumerate(dst):
      if 'numarith' in x[6].split(): continue
      seen += 1
      if seen == int(to): idx = i; break
    dst.insert(idx, r)
  out = []
  for k, rs in blocks.items():
    for i, r in enumerate(rs): out.append(r[:3] + [str(i + 1)] + r[4:])
  with open(os.path.join(HERE, 'order_web.tsv'), 'w') as f:
    f.write('\t'.join(COLS) + '\n')
    for r in out: f.write('\t'.join(r) + '\n')
  print('wrote order_web.tsv: %d rows, %d moves' % (len(out), len(moves)))

if __name__ == '__main__':
  main()
