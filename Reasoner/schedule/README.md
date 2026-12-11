# The tables of the automatic schedule

`make_auto_runs` (Reasoner/makeguide.c) writes the runs of the automatic
schedule from these tables. `gen.py` turns them into
`Reasoner/schedule_tables.h`. The build uses only the header, so it needs no
Python.

To change the schedule:

1. Edit `runs.tsv`, `order.tsv` or `order_web.tsv`.
2. Run `python3 Reasoner/schedule/gen.py`.
3. Commit the tables and the header together.

`python3 Reasoner/schedule/gen.py --check` fails when the header differs from
the tables. `Test/schedule/run.sh` runs this check. It also compares the
schedule with the code of before the tables (`Test/schedule/makeguide_old.c`)
on a grid of input facts. The mode of the comparison (see
`Test/schedule/schedgrid.c`) follows the changes of the tables: `exact` for
the tables as extracted, `norepeat` after the removal of the repeated runs,
`sameset` after the change of the order inside the blocks. It also checks
the lists with compactstrats and the browser lists by the modes `subset` and
`compact`. Run it after a
change of the tables; it is not part of `Test/regress.py`.

## The key compactstrats

With `-compactstrats` or the key `"compactstrats":1` the schedule leaves out
the runs without any known proof: the runs whose rows in `order.tsv` and
`order_web.tsv` all have 0 in `proofs`. A run with a proof in one form,
division, size class or block keeps all its rows. A new row gets `-` in
`proofs` (no count yet), and its run is kept. When the counts are written
again, the set of runs left out changes with them. The browser build always
uses compactstrats.

## The order of a list

The rows of a list are ordered by the known proofs of their runs: the problems
proved by a form of the run (its text with the added keys and rule values of
an input) in 180 s tests of CASC-J13 and CASC-30 and in later tests. A row
comes earlier when it has more proofs (1) in its division and size class at
its limit; on a tie (2) in the size classes next to it and at the limits of the
time slices next to it; (3) with the same keys at any limit and size in its
division; (4) in all divisions; then (5) when it has fewer restricting keys.
Rows without any known proof keep their order after the rows with proofs, and
so do the rows of a tie. A row whose limit lies in another time slice than its
block keeps its position.

## runs.tsv

One line per run text.

* `run`: the name of the run, used in the order files.
* `text`: the run as it is written into the guide. `%d` is the time limit.
  `{Q}` is the value of `query_preference` by the query rule of the row.
  `{S}` is the sine value: 5 from 500 input clauses, else 2. `{F}` is
  `, "flatten_goal": 2` for eqpre 2 and 4 (unit equality with a flat goal,
  up to 5 or from 16 input clauses), else nothing.
* `note`: where the run comes from. For the avatar and SInE runs it names
  the problem that the run proved.

## order.tsv and order_web.tsv

One line per row of a list. A list holds the runs of one division, one size
class and one block, in the order of the schedule. `order_web.tsv` holds the
lists of the browser build (`__EMSCRIPTEN__`): one list per division and size
class, all in block 1. The browser build runs one run after another, so its
list starts with the runs most likely to give a proof soon: the rows are
ordered by the known proofs per second of their limit, with the levels of the
order above; the rows without any count come after them, by the limit, then in
their earlier order. Its limits are numbers. It has no prop block and no special
block, and its LTB mode writes no runs.

* `division`: UEQ (unit equality), FEQ (equality, not only units), FNE (no
  equality).
* `size`: the class of the input clause count. UEQ: `<10`, `10-500000`,
  `>500000`. FEQ and FNE: `<10`, `10-99`, `100-999`, `1000-9999`,
  `10000-500000`, `>500000`.
* `block`: 1 to 5. The limits of the blocks are 0.1, 1, 5, 25 and 125 s.
  Above 500 000 clauses the first block has 5 s, and the limits are 5, 50,
  250, 1250 and 6250 s.
* `position`: the place of the row in its list, from 1.
* `run`: the run of `runs.tsv`.
* `limit`: `B` the limit of the block, `5B` five times it, a number the limit
  in tenths of a second.
* `condition`: the facts that the input must have, all of them; `-` none.
* `unless`: the row is left out when the input has all of these facts; `-`
  none.
* `add_keys`: the keys added at the end of the run, in this order: `lpo` the
  LPO keys of lpo_auto (equality, 50 input clauses or more), `eqpre` the keys
  of eqpre_auto for unit equality, `bd` the key back_demod 1 of
  back_demod_auto 1, `fg1` the key flatten_goal 1 of eqpre_auto for FEQ.
* `proofs`: the known proofs of the row's forms in all divisions, at any
  limit and size, or `-` for no count yet: written by the order script, read
  by gen.py for the key compactstrats.
* `query_rule`: the value of `{Q}`. `q1`: 1 when qp1ok, else 0. `q12`: 2
  when qp2ok, else as `q1`.

The facts of a condition (computed in `make_auto_guide`,
Reasoner/analyze.c): `queryok`, `qp1ok`, `qp2ok`, `qp3ok` (the query
preference can be used), `sineok` (more than 50 input clauses), `eqpre_feq`,
`lpo`, `sine_auto`, `longrun`, `gjrun`, `eqwrun`, `urr_auto` (the schedule
keys of these names apply to the input), `kb` (a shared knowledge base),
`ltb` (the LTB mode), `ordinary_fo` (not unit equality, no knowledge base,
not the LTB mode), `eqpre==N`, `bd==N`, `ground_block==N`, `probsize>=N` and
`probsize<N` (the input clause count). A `!` before a fact negates it.

Above 100 000 000 input clauses the code of before the tables wrote no runs
of the base schedule. The rows of those runs have the condition
`probsize<100000000`.
