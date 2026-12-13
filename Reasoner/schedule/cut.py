#!/usr/bin/env python3
# Writes the column keep of Reasoner/schedule/order.tsv and order_web.tsv (the
# cut levels of the key strategies) and puts the cover rows first in the
# blocks 1 and 2 of order.tsv. See Doc/AUTOMATIC_SCHEDULE.md, section 5.
#
# Use: python3 Reasoner/schedule/cut.py --big DIR [--big DIR] --allstrat DIR [--allstrat DIR]
#   --big DIR       a 4-core 180 s run: DIR/results.jsonl and DIR/out/<DIV>__<problem>.txt
#   --allstrat DIR  a run of every strategy on every problem for 1 s:
#                   DIR/successes.jsonl and DIR/strategies_*.jsonl
#   --check         print the counts, write nothing
#
# The evidence of a row is its run (the name in runs.tsv):
#   class evidence     the run proved a problem of the row's division and size
#                      class in a --big run; in a thin class (fewer than THIN
#                      proofs in all --big runs) any problem of the division
#   division evidence  the run proved a problem of the division in a --big run
#   cover              the run is in the greedy cover of all problems of the
#                      class proved in 1 s, or in 0.1 s, in the --allstrat runs
# The levels (the column keep): strong rows are kept by every value of the key
# strategies, default rows by default and all, all rows only by all.
#   block 1         strong: class evidence or cover; else default
#   block 2         strong: class evidence or cover; else all
#   block 3         strong: class evidence or cover; default: division evidence; else all
#   blocks 4 and 5  strong: class or division evidence; else default
#   a row with - in proofs (a new row without counts) is strong
#   order_web.tsv   strong: class or division evidence, cover, or a new row;
#                   default: a run with a known proof (the column proofs); else all
#                   (this order_web.tsv is temporary: single.py writes it anew
#                   from order.tsv and moves.tsv)
# The front of a block: in block 1 the greedy cover of 90% of the 0.1 s proofs,
# then of 90% of the 1 s proofs, among the rows of block 1; in block 2 the
# greedy cover of 90% of the 1 s proofs among the rows of block 2. These rows go
# first in the order of the greedy choice; the other rows keep their order.
# The rows of the condition numarith and the add-key nai2 (arith.py) are dropped
# on reading. Run arith.py, then single.py (which writes order_web.tsv anew from
# order.tsv and moves.tsv) and gen.py after this script.
import argparse, collections, glob, itertools, json, os, re

HERE = os.path.dirname(os.path.abspath(__file__))
THIN = 20
LPO = ', "term_ordering":"lpo", "term_precedence":"arity"'
ADDS = {'lpo': [LPO], 'bd': [', "back_demod": 1'],
        'eqpre': [', "eq_unfold": 2', ', "eq_unfold": 2, "flatten_goal": 2'],
        'fg1': [', "flatten_goal": 1']}

def read(name):
  lines = open(os.path.join(HERE, name)).read().rstrip('\n').split('\n')
  return lines[0].split('\t'), [l.split('\t') for l in lines[1:]]

def sizeclass(div, n):
  if n > 500000: return '>500000'
  if n < 10: return '<10'
  if div == 'UEQ': return '10-500000'
  if n < 100: return '10-99'
  if n < 1000: return '100-999'
  if n < 10000: return '1000-9999'
  return '10000-500000'

def classify(txt):
  "the division and size class of a problem as gkc gives them, from its output"
  st = {k: int(v) for k, v in re.findall(r'^(in_\w+_count|in_clause_count):\s+(\d+)', txt, re.M)}
  if 'in_clause_count' not in st: return None
  n = st['in_clause_count']
  eqn = st['in_poseq_clause_count'] + st['in_negeq_clause_count']
  div = 'UEQ' if (n == st['in_unit_clause_count'] and n == eqn) else ('FEQ' if eqn else 'FNE')
  return div, sizeclass(div, n)

def variants(text, adds):
  "the final keys of a row, without max_dseconds, for every value of its placeholders and added keys"
  base = text.rstrip()
  assert base.endswith('}')
  base = base[:-1]
  al = [] if adds == '-' else adds.split(',')
  out = set()
  for q in '012':
    for s in '25':
      for f in ['', ', "flatten_goal": 2']:
        for choice in itertools.product(*[[''] + ADDS[a] for a in al]):
          x = base.replace('%d', '1').replace('{Q}', q).replace('{S}', s).replace('{F}', f)
          d = json.loads(x + ''.join(choice) + '}')
          d.pop('max_dseconds', None)
          out.add(json.dumps(d, sort_keys=True))
  return out

def run_of_proof(txt):
  "the keys of the run that gave the proof, or None (a special stage, no run)"
  if re.search(r'^by special stage', txt, re.M): return None
  m0 = re.search(r'^by run (\d+) fork (\d+) strategy', txt, re.M)
  if not m0: return None
  m = re.search(r'^\*\*\*\* run %s fork %s starts with strategy\n(\{.*)' % m0.groups(), txt, re.M)
  if not m:
    g = [x for x in txt.split('\n')[:5000] if x.startswith('{"max_dseconds')]
    k = int(m0.group(1))
    if k > len(g): return None
    m = re.match(r'(\{.*)', g[k - 1])
  d, _ = json.JSONDecoder().raw_decode(m.group(1))
  d.pop('max_dseconds', None); d.pop('max_seconds', None)
  return json.dumps(d, sort_keys=True)

def greedy(rows, key, share=1.0):
  "row indexes of a greedy cover of share of the problems in rows[i][key]"
  allp = set().union(*[r[key] for r in rows]) if rows else set()
  left = set(allp); pick = []
  while left and len(allp) - len(left) < share * len(allp):
    best = max(range(len(rows)), key=lambda i: len(rows[i][key] & left))
    if not rows[best][key] & left: break
    pick.append(best); left -= rows[best][key]
  return pick

def main():
  ap = argparse.ArgumentParser()
  ap.add_argument('--big', action='append', required=True)
  ap.add_argument('--allstrat', action='append', required=True)
  ap.add_argument('--check', action='store_true')
  a = ap.parse_args()
  rh, runs = read('runs.tsv')
  text = {r[0]: r[1] for r in runs}
  oh, orows = read('order.tsv')
  wh, wrows = read('order_web.tsv')
  cols = ['division', 'size', 'block', 'position', 'run', 'limit', 'condition', 'unless',
          'add_keys', 'query_rule', 'proofs']
  for h in (oh, wh): assert h[:11] == cols, h
  orows = [r[:11] for r in orows]; wrows = [r[:11] for r in wrows]
  # the rows and marks of numeric instantiation (arith.py) are not test rows:
  # drop them here; arith.py writes them again after this script
  def bare(rows):
    out = []
    for r in rows:
      if 'numarith' in r[6].split(): continue
      ad = [x for x in r[8].split(',') if x not in ('-', 'nai2')]
      r[8] = ','.join(ad) if ad else '-'
      out.append(r)
    return out
  orows = bare(orows); wrows = bare(wrows)
  V = {}
  for r in orows + wrows:
    if (r[4], r[8]) not in V: V[(r[4], r[8])] = variants(text[r[4]], r[8])
  cellruns = collections.defaultdict(set)  # (div, size) -> {(run, adds)}
  for r in orows: cellruns[(r[0], r[1])].add((r[4], r[8]))
  # the classes of the problems and the evidence of the --big runs
  cls = {}
  E = collections.defaultdict(set); Ed = collections.defaultdict(set); N = collections.Counter()
  for d in a.big:
    for l in open(os.path.join(d, 'results.jsonl')):
      r = json.loads(l)
      f = os.path.join(d, 'out', '%s__%s.txt' % (r['division'], r['problem']))
      if not os.path.exists(f): continue
      txt = open(f, errors='replace').read()
      c = classify(txt)
      if not c: continue
      cls['%s/%s.p' % (r['division'], r['problem'])] = c
      if r['result'] != 'proof': continue
      N[c] += 1
      k = run_of_proof(txt)
      if not k: continue
      for run, adds in cellruns[c]:
        if k in V[(run, adds)]: E[c].add(run); Ed[c[0]].add(run)
  # the proofs of the --allstrat runs: keys -> [(problem, cpu)]
  proofs = collections.defaultdict(list)
  for d in a.allstrat:
    for l in open(os.path.join(d, 'successes.jsonl')):
      r = json.loads(l)
      if r['p'] in cls: proofs[json.dumps(r['strategy'], sort_keys=True)].append((r['p'], r['cpu']))
  def proved(run, adds, c):
    p1 = set(); p01 = set()
    for k in V[(run, adds)]:
      for p, cpu in proofs.get(k, []):
        if cls[p] == c:
          p1.add(p)
          if cpu <= 0.1: p01.add(p)
    return p1, p01
  # the native lists
  lists = collections.defaultdict(list)
  for r in orows: lists[(r[0], r[1], int(r[2]))].append(r)
  out = []; keep = {}
  report = []
  for (div, size, block), rows in lists.items():
    c = (div, size)
    info = []
    for r in rows:
      p1, p01 = proved(r[4], r[8], c)
      info.append({'p1': p1, 'p01': p01})
    if block == 1:
      front = greedy(info, 'p01', 0.9)
      rest = [i for i in range(len(rows)) if i not in front]
      front += [rest[i] for i in greedy([info[i] for i in rest], 'p1', 0.9)]
    elif block == 2:
      front = greedy(info, 'p1', 0.9)
    else:
      front = []
    order = front + [i for i in range(len(rows)) if i not in front]
    lists[(div, size, block)] = [(rows[i], info[i]) for i in order]
  for div, size in {(k[0], k[1]) for k in lists}:
    c = (div, size)
    b1 = lists.get((div, size, 1), []); b2 = lists.get((div, size, 2), [])
    cover = {b2[i][0][4] for i in greedy([x[1] for x in b2], 'p1')}
    cover |= {b1[i][0][4] for i in greedy([x[1] for x in b1], 'p01')}
    ec = set(E[c]) | (Ed[div] if N[c] < THIN else set())
    keep[c] = (ec | cover, ec | Ed[div])
    for block in range(1, 6):
      n = collections.Counter()
      for r, _ in lists.get((div, size, block), []):
        k1, k2 = keep[c]
        if r[10] == '-': lev = 'strong'
        elif block in (1, 2, 3) and r[4] in k1: lev = 'strong'
        elif block in (4, 5) and r[4] in k2: lev = 'strong'
        elif block == 1 or block in (4, 5): lev = 'default'
        elif block == 3 and r[4] in Ed[div]: lev = 'default'
        else: lev = 'all'
        r.append(lev); n[lev] += 1
      report.append((div, size, block, n['strong'], n['default'], n['all'], N[c]))
  # write the native rows in the order of the file, the lists renumbered
  seen = set(); newo = []
  for r in orows:
    k = (r[0], r[1], int(r[2]))
    if k in seen: continue
    seen.add(k)
    for i, (x, _) in enumerate(lists[k]):
      x[3] = str(i + 1); newo.append(x)
  # the browser lists
  known = {r[4] for r in orows + wrows if r[10] == '-' or int(r[10]) > 0}
  for r in wrows:
    c = (r[0], r[1])
    k1, k2 = keep.get(c, (set(), set()))
    if r[10] == '-' or r[4] in k1 or r[4] in k2: r.append('strong')
    elif r[4] in known: r.append('default')
    else: r.append('all')
  print('division size block strong default all (proofs in the --big runs)')
  for x in sorted(report): print(*x)
  print('web:', collections.Counter(r[11] for r in wrows))
  if a.check: return
  for name, rows in (('order.tsv', newo), ('order_web.tsv', wrows)):
    with open(os.path.join(HERE, name), 'w') as f:
      f.write('\t'.join(cols + ['keep']) + '\n')
      for r in rows: f.write('\t'.join(r) + '\n')
  print('wrote order.tsv and order_web.tsv')

main()
