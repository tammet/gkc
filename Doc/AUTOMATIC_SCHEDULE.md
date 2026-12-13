# The automatic schedule: how it is generated, changed and shown

This guide explains how gkc builds its automatic schedule ("auto guide") from tables. It also gives recipes for
changes and ways to look at a schedule. It describes gkc 2.0.

Related documents:
- `Reasoner/schedule/README.md`: the short reference of the table columns.
- `Doc/strategy_reference.md`: the keys of single runs and the schedule keys (`lpo_auto`, `sine_auto`,
  `strategies` and others).
- `Doc/DEVELOPMENT_GUIDE.md`: the build and the regression tests.

## 1. What the schedule is

Without a strategy file, gkc writes a strategy text of its own for the input: the auto guide. Its list `runs`
holds several hundred runs. Each run is one search with its own keys and its own time limit `max_dseconds`
(tenths of a second of CPU time).

- **Blocks.** The runs come in five blocks (also called iterations or time slices). The block limits are 0.1,
  1, 5, 25 and 125 s. For an input above 500,000 clauses they are 5, 50, 250, 1250 and 6250 s. Most runs of a
  block have the block limit. A few rows have their own limit (section 4).
- **Lists.** The runs of one block come from one list of the tables. A list is chosen by three things:
  - the division: `UEQ` (only unit equalities), `FEQ` (equality, not only units) or `FNE` (no equality);
  - the size class: the count of input clauses;
  - the block.
- **Facts.** The rows of a list have conditions on facts of the input: for example "a query preference can be
  used" or "the key `lpo_auto` applies". A row whose condition fails is not written.
- **Two parts outside the tables.**
  - The prop block: runs of propositional and ground methods, after the 1 s block, with the key
    `ground_block`.
  - The special block: helper processes with keys that act on the whole input, started after the 1 s block in
    a call with 4 or more processes. Only Linux builds have it, and only for an input file. It applies to
    inputs that are not unit equality, without a shared KB and not in the LTB mode. Each stage has its own
    size class (section 6).
- **Forks.** With `-parallel N`, run number i (from 1) goes to fork (i-1) mod N (`Reasoner/rmain.c`). Each fork
  runs its runs in order. A run ends at its limit, at a proof, or when its search ends without a proof.

## 2. The files

| File | Role |
|---|---|
| `Reasoner/schedule/runs.tsv` | One line per run text (378 runs): `run` (name, for example `r117`), `text`, `note` (where the run comes from) |
| `Reasoner/schedule/order.tsv` | One line per row of a native list: division, size class, block, position, run, limit, condition, unless, added keys, query rule, proofs, keep |
| `Reasoner/schedule/order_web.tsv` | The same columns for one process (the browser build, and the native build with `-parallel 0` or 1): the blocks of `order.tsv` with a few moves; written by `single.py` |
| `Reasoner/schedule/moves.tsv` | The moves of rows for one process, for fast proofs of the examples of logictools.org and of the tutorial (section 5) |
| `Reasoner/schedule/single.py` | Writes `order_web.tsv` from `order.tsv` and `moves.tsv` (section 5) |
| `Reasoner/schedule/cut.py` | Writes the column `keep` and puts the cover rows first, from the result files of test runs (section 5). It drops the rows of `arith.py` on reading and also writes an `order_web.tsv`, which `single.py` replaces |
| `Reasoner/schedule/arith.py` | Writes the rows of numeric instantiation into `order.tsv` (section 5); run after `cut.py` and before `single.py` |
| `Reasoner/schedule/gen.py` | Writes `Reasoner/schedule_tables.h` from the three tables; `--check` fails when the header differs from the tables |
| `Reasoner/schedule_tables.h` | Generated, committed. The arrays `gs_runs`, `gs_rows`, `gs_lists`, `gs_lists_web` and the function `gs_cond` |
| `Reasoner/makeguide.c` | `make_auto_runs`, `gs_write_block`, `gs_write_row`, `gs_sizeclass`; the table `special_stages`; the schedule keys `wr_*_auto` (`wr_eqpre_auto` is in `Reasoner/eqpreproc.c`), `wr_strategies` (`wr_strategies_value`) and `wr_arith_mode` (the key `arith`, `wr_arith_mode_value`) |
| `Reasoner/makeguide.h` | `guide_facts` (the facts of an input); the texts of the added keys (`LPO_AUTO_FEQ_LARGE_KEYS`, `BD_AUTO_KEYS`) |
| `Reasoner/analyze.c` | `make_auto_guide`: computes the facts, calls `make_auto_runs`, finds the start of the special block. `make_ground_block`: the prop block |
| `Reasoner/rmain.c` | Runs the guide: the forks, the helper of the special block (`SPECIAL_HELPER_SECONDS` 20) |
| `Reasoner/schedule/schedtool.py` | Planned (section 9): show, list, collect proof records, reorder |

The build reads only the header, so it does not need Python. A person changes the three tables, runs `gen.py`,
and commits the tables and the header together.

## 3. From the input to the runs

1. **`make_auto_guide` (`Reasoner/analyze.c`)** reads the input statistics. It computes the facts of
   `guide_facts`:
   - `probsize`, the count of input clauses;
   - `eq` and `ueq`, for equality and for only unit equalities;
   - `kb`, a shared knowledge base;
   - `guideparam`, which is 1 in the LTB mode;
   - the query facts `queryok`, `qp1ok`, `qp2ok`, `qp3ok`, and `sineok` (more than 50 clauses). `queryok` is
     always 1 at present (`Reasoner/analyze.c`), so a condition `queryok` always holds and `unless queryok qp1ok`
     means `unless qp1ok`;
   - `single`, one process (the browser build, or `-parallel` 0 or 1): the lists of `order_web.tsv`; `web`,
     the browser build; `numarith`, a number with an arithmetic symbol or with equality in the input, or the
     key `arith` `on` (section 5);
   - the facts of the schedule keys: `eqpre`, `eqpre_feq`, `lpo`, `bd`, `sine_auto`, `longrun`, `gjrun`,
     `eqwrun`, `urr_auto`, `ordinary_fo`, `ground_block`.
   A schedule key such as `lpo_auto` 0 turns its fact off, so the rows that need the fact are not written.
2. **`make_auto_runs` (`Reasoner/makeguide.c`)** loops over the five blocks:
   - The block limit starts at 1 (5 s, `50`, above 500,000 clauses) and is then multiplied by 10, 5, 5 and 5.
   - For each block it calls `gs_write_block`.
   - After the second block (1 s), it records the position for the special block and calls the prop block
     writer.
   - It writes a blank line after each of the first four blocks. The closing of the guide adds one after
     the fifth.
   - In the LTB mode, `min_loop` and `max_loop` choose the blocks.
   - With `ground_block` 2 alone, only the prop block is written.
3. **`gs_write_block`** picks the list `gs_lists[division][size class][block]` (`gs_lists_web` for one process: the browser
   build). It writes each row in list order, but skips a row when:
   - the row's `keep` level is below the value of the key `strategies` (section 5);
   - the condition of the row fails;
   - the `unless` facts of the row all hold.
4. **`gs_write_row`** writes the run text with its substitutions (section 4) and the added keys before the
   closing brace.
5. **`make_auto_guide`** counts the runs before the special block position and stores the start run of the
   special block. It then closes the guide.

The size class (`gs_sizeclass`):

| Division | Size classes (input clauses) |
|---|---|
| UEQ | `<10`, `10-500000`, `>500000` |
| FEQ, FNE | `<10`, `10-99`, `100-999`, `1000-9999`, `10000-500000`, `>500000` |

**One process.** The browser build (`__EMSCRIPTEN__`) and the native build with `-parallel 0` or 1 (the fact
`single`) use the lists of `order_web.tsv`: the blocks of `order.tsv` with a few moves (section 5). The native
build with 2 processes or more uses `order.tsv`. The browser build differs in three more points:
- The key `strategies` is `strong` by default, not `default`.
- It has no prop block and no special block.
- The condition fact `web` holds only there; a 5 s row moved into the 0.1 s block has it.

## 4. The tables in detail

### runs.tsv

The `text` is the run as it appears in the guide, with four placeholders:

| Placeholder | Value |
|---|---|
| `%d` | the limit of the row, in tenths of a second |
| `{Q}` | the value of `query_preference` by the query rule of the row |
| `{S}` | the `sine` value: 5 from 500 input clauses, else 2 |
| `{F}` | `, "flatten_goal": 2` for `eqpre` 2 and 4 (unit equality with a flat goal, up to 5 or from 16 input clauses), else nothing |

The text must be one JSON object with exactly one `%d`, and it ends with `}`. The `note` is not used by the
code. It says where the run comes from, for example `base schedule`, `urr_auto`, or `avatar table: GEO330+1
(303 clauses): 0.76 s`.

### order.tsv and order_web.tsv

| Column | Meaning |
|---|---|
| `division` | `UEQ`, `FEQ`, `FNE` |
| `size` | the size class (section 3) |
| `block` | 1 to 5, in both files |
| `position` | the place in the list, 1, 2, 3 ... without gaps; `gen.py` stops on a gap |
| `run` | a name of `runs.tsv` |
| `limit` | `B` the block limit, `5B` five times it, or a number in tenths of a second |
| `condition` | facts separated by spaces, all required; `-` none |
| `unless` | the row is left out when the input has all of these facts; `-` none |
| `add_keys` | codes separated by commas, written in this order before the closing brace: `lpo` the LPO keys of `lpo_auto` (only from 50 input clauses), `eqpre` the keys of `eqpre_auto`, `bd` `back_demod` 1, `fg1` `flatten_goal` 1 for FEQ, `ai2` `arith_instantiation` 2, `nai2` `arith_instantiation` 2 only with the fact `numarith` |
| `query_rule` | `{Q}`: `q1` gives 1 when `qp1ok`, else 0; `q12` gives 2 when `qp2ok`, else as `q1`; `-` no rule |
| `proofs` | the known proofs of the run's forms in all divisions; `-` no count yet |
| `keep` | the cut level of the row: `strong`, `default` or `all` (section 5) |

The facts of a condition: `queryok`, `qp1ok`, `qp2ok`, `qp3ok`, `sineok`, `eqpre_feq`, `lpo`, `sine_auto`,
`longrun`, `gjrun`, `eqwrun`, `urr_auto`, `kb`, `ltb`, `ordinary_fo`, `web`, `numarith`, the comparisons `eqpre==N`, `bd==N`,
`ground_block==N`, `probsize>=N`, `probsize<N`, and each of these with `!` for "not".

An example row, from the 1 s block of FEQ with 10 to 99 clauses:

```
FEQ	10-99	2	104	r241	B	sine_auto	queryok qp1ok	lpo	-	0	all
```

Read it as follows:
- Run `r241` stands at position 104 with the block limit, 10 tenths. (Positions change when rows are added
  before it: `arith.py` added two rows to each block.)
- It is written only when the fact `sine_auto` holds.
- It is left out when both `queryok` and `qp1ok` hold.
- The LPO keys are added from 50 input clauses.
- Its keep level is `all`, so only `-strategies all` uses the row.

### What gen.py writes

- `gs_runs`: the texts.
- `gs_cond(c, f)`: one `case` per distinct condition text; condition 0 is "true".
- `gs_rows`: `{run, limit, cond, unless, qrule, adds, keep}`. The limit is 0 for `B`, -5 for `5B`, else the
  number. `keep` is 0 for `all`, 1 for `default` and 2 for `strong`.
- `gs_lists[3][6][5][2]` and `gs_lists_web`: the first row and the row count of each list. The rows of a list
  are consecutive in `gs_rows`.

## 5. The order of a list and the key `strategies`

The rows of a native list are ordered by the known proofs of their run.

**Proof records.** A proof record is one problem proved by one run in a test. Its run is named by the line
`by run N [fork F] strategy {...}` of the gkc output. The present records come from three sources:
- the 4-core 180 s runs on CASC-J13 and on the CASC-30 problems that CASC-J13 does not have;
- the captures of runs added later;
- the proofs found by the helper and by the prop block, which no row matches.

**Forms.** A form of a row is one final text of the row: with its added keys, its `{Q}`, `{S}` and `{F}`
values, and its limit. A row with the LPO keys has a plain form and an LPO form.

**The sort key.** For a row in its list:
1. the problems of its cell (division and size class) proved by a form of the row at its limit;
2. then the problems proved by the same forms in the two neighbouring size classes, and by the same keys at
   the limits of the two neighbouring time slices;
3. then the problems proved by the same keys anywhere in the division;
4. then the problems proved by the same keys in all divisions;
5. then fewer restricting keys, such as `hardness_pref`, `query_focus`, the `prohibit_*` items, the `max_*`
   limits and the SInE keys.

The order script is outside the repository (see below); these levels describe that script.

Ties keep the earlier order. Rows with no count at levels 1 to 4 keep their earlier order after all rows with a
count. Rows whose limit lies in another time slice than their block keep their positions: the long and
ground-join UEQ runs at `5B`, and the short runs at the start of the first block above 500,000 clauses.

**The lists for one process** (`order_web.tsv`, 2026-12-13). They are the blocks of `order.tsv` with a few
moves, so that the examples of logictools.org and of `Examples/` get fast proofs. `Reasoner/schedule/single.py`
copies the blocks and applies the moves of `Reasoner/schedule/moves.tsv`:
- a row of the 0.1 s block moves to another position in that block;
- a row of the 1 s or 5 s block moves into the 0.1 s block with its own limit of 1 s or 5 s. A moved 5 s row
  gets the condition fact `web`, so only the browser build runs it there.

A moved row is `strong`. A row of `moves.tsv` names its row by division, size class, block, run, condition,
add_keys and query_rule, and gives the new position in the 0.1 s block. The moves apply in their order.

The moves of December 2026 came from a measurement of every row alone on every example of its class, native
and in the browser build under node (`Dev/Bench/runs/fastproof-20261213`). Tanel set the rules:
- a 0.1 s row moves only if some example gets over 0.3 s faster; it goes to the latest position that gives
  this gain, so the cover rows stay first;
- a 1 s row moves only if some example gets over 1 s faster;
- at most two 5 s rows move, only for a browser gain over 5 s, with no other browser example over 2 s slower;
- the browser is taken as about 5 times slower than the native build.

Seven moves met the rules. Measured with the whole lists, they changed the times as follows:

| | Blocks without moves | With the moves |
|---|---|---|
| browser build, node slowed to about 5 times native, 37 proved logictools examples | total 43.3 s, slowest 10.3 s (lt22) | total 23.2 s, slowest 1.4 s |
| native `-parallel 0`, 81 proved examples | total 25.4 s, slowest 7.0 s (blocks2.txt) | total 9.2 s, slowest 0.9 s |

No example lost its proof. Every other problem of the five changed classes pays the moved rows: up to 1 s for
each moved 1 s row it reaches, and in the browser up to 5 s for the moved 5 s row of UEQ 10-500000.

**A moved row needs a measured limit.** The search of a run depends on its limit: from half of the limit on,
the run keeps only clauses lighter than the average (section 10). A run that proves an example in 0.1 s with the
limit 0.1 s may fail with the limit 2 s. Test a run alone with `-strategytext` and the limit it will have.

**The rows of numeric instantiation** (2026-12-13). `Reasoner/schedule/arith.py` writes them into
`order.tsv`, after `cut.py` and before `single.py`. With the original rows r1, r2, r3, ... of a block, where r1
and r2 are the cover rows, the block becomes (Tanel's rule):

```
r1, r2, r1arith, r2arith, r3, r4, r5arith, r6, r7, r8arith, ...
```

- r1arith and r2arith are new rows: copies of r1 and r2 with the condition `numarith` and the add-key `ai2`
  (`"arith_instantiation": 2`), `-` in `proofs` and `strong` in `keep`. 150 rows in 75 blocks.
- r5, r8, r11, ... get the add-key `nai2`: `"arith_instantiation": 2` only when `numarith` holds; else the row
  is as before. 1665 rows.

`numarith` holds when the input has a number together with an arithmetic function or predicate or with
equality, or with the key `arith` set to `on` (`Doc/ARITHMETIC_INSTANTIATION.md`). No problem of CASC-J12,
CASC-J13 or CASC-30 has a number in a term, so their schedules are as before. `arith.py` first removes the rows
and marks it wrote before, so it can run again. `cut.py` drops them when it reads `order.tsv`, so after a new
`cut.py` run `arith.py`, `single.py` and `gen.py` in this order. The positions of `moves.tsv` count the rows
without `numarith`.

An AVATAR run sets `arith_instantiation` to 0 (`wr_avatar_methods_off`), so a `numarith` copy of an AVATAR
row would run the same search as the row itself. `arith.py` makes no copy of a row whose run has `"avatar":1`
(Tanel 2026-12-13). This leaves out 4 copies: r310 in FEQ 100-999 block 3, r311 and r312 in FEQ 100-999 block
4, and r226 in FNE `<10` block 4; these blocks have 1 or 0 copies.

**The `proofs` column** holds level 4 of the row. A new row gets `-`.

At present the order and the counts are written by a script outside the repository. Section 9 proposes to add
it as `schedtool.py reorder`. Until then, a manual change keeps the written order, and a new row gets `-` in
`proofs`.

**The cover rows first** (2026-12-13). `Reasoner/schedule/cut.py` puts a few rows first in the 0.1 s and 1 s
blocks of each native list. These rows come from a run of every strategy on every CASC-J13 FOF and UEQ problem
for 1 s each. A greedy cover picks, again and again, the row that proves the most problems not yet proved.
- Block 1 starts with the greedy cover of 90% of the problems proved within 0.1 s, then of 90% of the problems
  proved within 1 s.
- Block 2 starts with the greedy cover of 90% of the problems proved within 1 s.
- The other rows keep their order after them. Blocks 3 to 5 keep the order of the proof counts.

**The key `strategies`** chooses the rows of the tables by the column `keep`:
- `all`: every row;
- `default`, the default of the native build: the rows marked `default` or `strong`;
- `strong`, the default of the browser build: the rows marked `strong`.

It is read before the input is parsed, from the guide or with `-addkeys`. The option `-strategies VALUE` sets
it too. The prop block and the special block are never cut.

`cut.py` writes the column `keep` from two kinds of runs:
- 4-core 180 s runs of the whole schedule (`--big`): today CASC-J13 at bfa8b20 and the CASC-30 problems that
  CASC-J13 does not have, at 1f7b642;
- runs of every strategy on every problem for 1 s (`--allstrat`): today CASC-J13 FOF and UEQ.

The evidence of a row is about its run (its name in `runs.tsv`):
- class evidence: the run proved a problem of the row's division and size class in a 180 s run. In a thin
  class, with fewer than 20 proofs in the 180 s runs together, any problem of the division counts.
- division evidence: the run proved a problem of the division in a 180 s run.
- cover: the run is in the greedy cover of all problems of the class proved within 1 s, or within 0.1 s.

The levels:

| Block | `strong` | `default` | `all` |
|---|---|---|---|
| 1 (0.1 s) | class evidence or cover | the other rows | none |
| 2 (1 s) | class evidence or cover | none | the other rows |
| 3 (5 s) | class evidence or cover | division evidence | the other rows |
| 4 and 5 | class or division evidence | the other rows | none |

- A row with `-` in `proofs` (a new row) is `strong`.
- `single.py` copies the levels into `order_web.tsv`; a moved row is `strong`.
- Above 500,000 clauses the blocks are 5, 50, 250, 1250 and 6250 s, but the rule goes by the block number.

The effect, for one problem of FEQ with 10 to 99 clauses:

| Block | Rows with `all` | `default` | `strong` |
|---|---|---|---|
| 1 (0.1 s) | 158 | 158 | 57 |
| 2 (1 s) | 153 | 55 | 55 |
| 3 (5 s) | 135 | 78 | 47 |

Run `python3 Reasoner/schedule/cut.py --check --big DIR ... --allstrat DIR ...` to see the counts of every
list, and without `--check` to write the column. The result runs are kept outside the repository (on the
development machine: `--big Dev/Bench/runs/j13-casc4x180 --big Dev/Bench/runs/c30only-4x180 --allstrat
Dev/Bench/runs/j13-fof-allstrat --allstrat Dev/Bench/runs/j13-ueq-allstrat`). After writing, run `arith.py`,
`single.py` and `gen.py`.

## 6. The parts outside the tables

**The prop block** (`make_ground_block`, `Reasoner/analyze.c`). The key `ground_block` 1 adds runs of
propositional and ground methods after the 1 s block. `ground_block` 2 writes only these runs. The block depends
on the input: for example, it is empty for an FNE input with function symbols. Its runs are written in code, not
in the tables. The block has 5 s per run. A unit equality input gets 2 runs,
an FEQ input with function symbols 4 runs, an input without function symbols
up to 4 runs, and an FNE input with function symbols none. No block is made
with a shared KB, in the LTB mode or with a strategy file. When the block has
a check run, the input clauses are copied before the forks. The runs and
their keys are in `Doc/GROUND_METHODS.md`, section 10, and under
`ground_block` in `Doc/strategy_reference.md`.

**The special block** (`special_stages`, `Reasoner/makeguide.c`). A stage has four parts:
- keys that act on the whole input (`pre_sine` with its parameters, `cnf_naming`, `presat`);
- one run text;
- up to three limits;
- a size class with or without equality.

The five stages (`special_stages`); the bounds of a size class are inclusive,
and the block applies only to inputs that are not unit equality, so "with
equality" means FEQ and "without" means FNE:

| Stage | Whole-input keys | Run | Limits | Input clauses | Problem it was made for |
|---|---|---|---|---|---|
| 1 | `pre_sine` 1, scope 2, tol 10, depth 1, g 0 | `negative_pref`, LPO | 0.1 s, 1 s | FEQ, 10000 to 500000 | LAT303+4 |
| 2 | `pre_sine` 1, scope 1, tol 10, depth 3, g 16 | `hardness_pref`, `sine` 2, LPO | 0.1 s, 1 s | FEQ, 10000 to 500000 | SEU427+4 |
| 3 | `cnf_naming` 4 | `unit` | 0.1 s, 1 s, 5 s | FNE, 100 to 999 | LCL652+1.010 |
| 4 | `pre_sine` 1 | `hardness_pref`, `sine` 5 | 0.1 s, 1 s, 5 s | FNE, 100 to 999 | LCL688+1.015 |
| 5 | `presat` 0 | a ground check run with `sine_v2` | 5 s | FEQ, 1000 to 10000 | SCT170+3 |

On CASC-J13 the stages gave 5 proofs that the other runs did not give. A
helper on a large input starts late: 58 to 80 s after the start of the call.

The flow of a call:
1. The last fork of a call with 4 or more processes reaches its first run after the 1 s block
   (`wr_special_start_run`). The call needs an input file, no output file, and a print token; the token
   exists only when the call forks.
2. It starts the stages that apply to the input one after the other, each as a helper, and waits for each.
   A helper is a new gkc process on the same input with these keys. With `-seconds`, a stage starts only
   when the call has at least 20 s left. The first helper proof ends the call.
3. All helpers of a call share 20 s of wall time.
4. Only the process that reads the one-byte print token from an anonymous pipe prints its proof.
5. The fork then continues with its own runs.

`special_block` 0 turns the block off, and 2 uses every stage (a test form). The stages are not rows of the
tables, because their keys must be read before the input is parsed.

**Table runs without a schedule key.** The rows added in the night of 10 to 11 December 2026 (six AVATAR
runs, the runs r275 to r277, and the `sine_v2` runs r313 and r323 to r326) have only the condition
`ordinary_fo`, some with a size condition (`probsize<500`, `probsize>=50` or `probsize<50`). No schedule key
turns them off. Each such run stands in the blocks up to about twice its proof time on the problem it was made
for, in the size class of that problem; the `note` column of `runs.tsv` names the problem.

**The schedule keys.** `lpo_auto`, `sine_auto`, `urr_auto`, `eqw_auto`, `long_auto`, `gj_auto`,
`back_demod_auto` and `eqpre_auto` are on by default. Each turns one fact on, and the fact enables the rows of
that group. They are read before the input is parsed (`Reasoner/guide.c`). For example, `-addkeys
'{"lpo_auto":0}'` removes the LPO rows and the LPO added keys. The key `arith` (`auto`, `on`, `off`; also the
option `-arith`) is read at the same time: `on` sets the fact `numarith` for every input, `off` leaves it out
and turns numeric instantiation off in every run (`Doc/ARITHMETIC_INSTANTIATION.md`).

## 7. How to change the schedule

Each recipe ends with the checks of section 7.9.

### 7.1 Move a run inside a list

Edit the `position` numbers of the list in `order.tsv`. The positions must stay 1, 2, 3 ... without gaps.
The run numbers of all later runs of the schedule change. Regress rows that expect a run number then change
their output.

### 7.2 Add a run

1. Add a line to `runs.tsv` with the next free name (`r379` and up in December 2026), the text with `%d`, and a
   note on its origin.
2. Add a row in `order.tsv` for each list and block where the run belongs.
   - The rule for a new run that proves new problems: put the run into the blocks up to the smallest block limit of at least
     about twice its one-run proof time, and not into longer blocks.
   - Put the row in the size class of the problems it proved.
   - Write `-` in `proofs` and `strong` in `keep`, so every value of `strategies` keeps the row.
3. Run `python3 Reasoner/schedule/single.py` to write the lists for one process again, then `gen.py`. A move
   only for one process goes into `moves.tsv`.

### 7.3 Remove a run

Delete its rows and renumber the positions of each list. The line in `runs.tsv` can stay, or it can go when no
row uses it. `gen.py` stops on a row that names a missing run.

### 7.4 Add a condition fact

1. Add a field to `guide_facts` (`Reasoner/makeguide.h`).
2. Set it in `make_auto_guide` (`Reasoner/analyze.c`).
3. Add the name to `FLAGS` in `gen.py`. A comparison like `probsize>=N` needs a change of the regular
   expression in `atom`.
4. List the fact in `Reasoner/schedule/README.md`.

### 7.5 Add a code of added keys

1. Add the code and its one-letter C form to `ADDS` in `gen.py`, for example `'fg1': 'F'`.
2. Add the text of the keys in `gs_write_row` (`Reasoner/makeguide.c`), with the facts that enable it.
3. If test runs compare the code's text (the cut levels), add it to `ADDS` in `cut.py` too. The codes of
   `arith.py` (`ai2`, `nai2`) are not there: `cut.py` drops them on reading.

The codes are written in the order of the column. A new code has to say where it stands relative to the others.

### 7.6 Add a placeholder

Add a case in `gs_write_row`, and describe it in this guide and in the README. Prefer a new run text when only a
few rows need the value.

### 7.7 Add a special stage

1. Add an entry to `special_stages` (`Reasoner/makeguide.c`), with the problem and the times in a comment.
2. The keys of the stage must be keys that are read before the input is parsed.
3. Check the limits with a run alone, and keep the 20 s wall time of all helpers in mind.

### 7.8 Change the block limits or the size classes

`make_auto_guide` (`Reasoner/analyze.c`) sets the first limit: 1 tenth of a second, or 50 tenths above
500,000 clauses. `make_auto_runs` multiplies it by 10, 5, 5 and 5 for the next blocks. The size classes are in `gs_sizeclass`, in `SIZES` and `UEQ_SIZES` of
`gen.py`, and in the program that orders the lists (section 9). A change of the classes needs new lists and new
counts, not only an edit.

### 7.9 The checks after a change

1. Run `python3 Reasoner/schedule/gen.py`, then `python3 Reasoner/schedule/gen.py --check`.
2. Build, and run `python3 Test/regress.py`. About 50 regress rows check printed schedule text.
3. Print the guide of a few problems of each division and size class before and after the change, and compare
   the prints (section 8.4).
4. Commit the tables and `Reasoner/schedule_tables.h` in one commit.

## 8. How to look at a schedule

### 8.1 The printed guide

```
gkc -tptp -parallel 4 -seconds 1 -print 13 PROBLEM.p > out.txt
```

The output holds the line `auto guide:`, then the guide up to the line `]}`. There is one run per line, and a
blank line between blocks. The guide depends on the input and on the keys of the call. Give the same
`-addkeys` as in the real call, for example `-addkeys '{"lpo_auto":0}'`. With `-print 16`, gkc also prints the
line `% special block: stages S, first run after the 1 s block N` for an input that is not unit equality.
S 0 and N -1 mean that no stage applies.

### 8.2 Blocks, forks and start times

`schedtool.py show` (section 9) turns a printed guide into a table:
- per block: the count of runs, the limits and the process-seconds;
- per run: its fork for `-parallel N`, and the latest start time in that fork.

The start time assumes that every earlier run of the fork uses its whole limit, so it is the latest start. In a
call with a special stage, the runs of the last fork after the 1 s block can start up to 20 s later, because
the fork waits for the helpers. Until the tool exists, the script in Appendix A does the same. Example for the
UEQ problem `Test/eqpre/u4_ueq_noflat.p` at 4 forks with `-strategies all` (the guide of `gkc -tptp -parallel 4
-seconds 1 -print 13 -strategies all Test/eqpre/u4_ueq_noflat.p`; with the default `strategies` the list has
260 runs):

```
346 runs in 5 blocks, 4 forks
block 1: 86 runs, limits 0.1 s, 8.6 process-seconds at most
block 2: 89 runs, limits 1, 5 s, 101.0 process-seconds at most
block 3: 82 runs, limits 5 s, 410.0 process-seconds at most
block 4: 46 runs, limits 25 s, 1150.0 process-seconds at most
block 5: 43 runs, limits 125 s, 5375.0 process-seconds at most
```

From the per-run lines, one can read whether a run of interest is reached within a time limit. The last run of
the 25 s block of this problem on 4 forks (run 303, fork 2) starts at most at 404.1 s. In a 180 s call it is
reached only when earlier runs end before their limits.

### 8.3 A list from the tables

The tables show all rows of a list, also those whose condition fails for a given input:

```
awk -F'\t' '$1=="FEQ" && $2=="100-999" && $3==2' Reasoner/schedule/order.tsv
```

`schedtool.py list FEQ 100-999 2` (planned) will print the same rows with their run texts and notes.

### 8.4 Compare two schedules

Print the guide of the same problems with two binaries, or with and without a key, and compare the prints with
`diff`. A loop over a list of problems with `-parallel 4 -print 13 -seconds 1` takes about a second per
problem. With `-parallel 0` or 1 the print shows the list for one process.

### 8.5 Which run found a proof

A proof output names its run:
- `by run N fork F strategy {...}`; with `-parallel 0` the line is `by run N strategy {...}`;
- `by special stage S input keys {...}` for a proof found by a helper.

The run number N counts from 1 in the printed guide. In a helper proof, N counts the runs of the stage.

## 9. Proposal: a schedule management program in the repository (not implemented)

**Recommendation: add one program, `Reasoner/schedule/schedtool.py`, next to `gen.py`.** The reasons for this
place:
- The tables, the generator and the README are already in `Reasoner/schedule/`, so one folder holds
  everything about the schedule.
- The build still needs no Python.
- The program reads only the tables and gkc outputs.

The program and its commands:

| Command | What it does |
|---|---|
| `show OUT [--forks N] [--keys]` | The table of section 8.2 from a printed guide |
| `list DIV SIZE BLOCK` | The rows of a list with their run texts and notes |
| `forms` | Every final text of every row, over a grid of facts. It builds and runs a small C program, `Reasoner/schedule/forms.c`, that includes `makeguide.c`, so the forms come from the same code as the schedule |
| `collect LIST OUT` | Proof records from gkc outputs. `LIST` gives per problem its division and its output file. A record holds the problem, the division, the input clause count, the strategy of the `by run` line, and the input keys of a special stage |
| `reorder RECORDS` | Orders every list by the levels of section 5, writes the `proofs` column, writes the browser lists, and writes a report of the old and new positions with the level values |
| `compare BIN1 BIN2 PROBLEMS` | Prints the guides of both binaries for the problems and lists the differences |

`gen.py` stays as it is, so that its use in the README and in commits does not change.

The parts exist today as scripts outside the repository: the order script, the forms program, the collector of
proof records and the view of section 8.2. The work would join them into one program with these commands, add
regress rows for `show` and for `reorder` on a small set of records, and document the record format. The
estimate is about one day.

The proof records themselves would stay outside the repository, because they come from benchmark runs. The
`proofs` column already holds the counts.

## 10. Limits and pitfalls

- **Buffer.** `make_auto_guide` allocates a fixed buffer (about 200 KB), and one run text with its keys may
  have at most `GS_MAXTEXT` 1024 bytes. A very long new run text needs a check of both.
- **Run numbers move.** Every change of a list before a run changes the run numbers after it. This affects the
  special block start, regress rows and the comparison of `by run` lines between versions.
- **The search depends on the limit.** From half of the run's limit on, the run keeps only derived clauses
  lighter than the average; from 70% only clearly lighter ones, from 90% none (`passed_ratio`,
  `Reasoner/derive.c`). So a run copied from a printed guide must keep its `max_dseconds`: with a longer limit
  it is a different search and may miss the proof.
- **Limits are tenths.** `max_dseconds` 10 is 1 s. A numeric limit in `order.tsv` is in tenths. The browser
  limits reach 62500, so the field is an `int`.
- **Equal runs.** Two rows that give the same final text in one list run the same search twice. The test rows
  of December 2026 have no such repeats; `arith.py` makes no `numarith` copy of an AVATAR row (section 5),
  which would repeat its row. A new row should be checked for this with the printed guide.
- **The last comma.** `make_auto_guide` replaces the last comma of the runs by a space. A run text must not end
  with a comma.
- **Facts outside the tables.** A run that needs a fact that is not in `guide_facts` cannot be a plain row.
  Add the fact first (section 7.4).
- **Keys read before parsing** (`pre_sine`, `cnf_naming`, `presat` and the schedule keys) have no effect in a
  run text, because the input is already parsed then. Such keys belong in a special stage.

## Appendix A: a viewer of a printed guide

This is the first form of `schedtool.py show`.

```python
#!/usr/bin/env python3
# Shows the automatic schedule that gkc printed with -print 13.
# Use: gkc -tptp -parallel 4 -seconds 1 -print 13 PROBLEM > out.txt
#      python3 schedview.py out.txt [--forks N] [--keys]
# It reads the run lines between "auto guide:" and "]}": every line that
# starts with { and has more text. A blank line ends a block.
# Run i (from 1) goes to fork (i-1) mod N, as in Reasoner/rmain.c. The start
# time assumes that every earlier run of the fork uses its whole limit, so it is
# the latest start; a run that ends early moves the later runs of its fork forward.
import json, sys

def read_guide(lines):
  blocks, cur, on = [], [], False
  for l in lines:
    s = l.strip()
    if s == 'auto guide:': on = True; continue
    if not on: continue
    if s == ']}': break
    if s.startswith('{') and s != '{':
      cur.append(json.loads(s.rstrip(', ')))
    elif s == '' and cur:
      blocks.append(cur); cur = []
  if cur: blocks.append(cur)
  return blocks

def short(r):
  keys = dict(r); keys.pop('max_dseconds', None)
  st = '+'.join(keys.pop('strategy', []))
  rest = ' '.join('%s=%s' % (k, json.dumps(v, separators=(',', ':'))) for k, v in keys.items())
  return (st + ' ' + rest).strip()

def main():
  args = sys.argv[1:]
  forks = int(args[args.index('--forks') + 1]) if '--forks' in args else 4
  showkeys = '--keys' in args
  files = [a for a in args if not a.startswith('--') and not a.isdigit()]
  lines = open(files[0]).read().splitlines() if files else sys.stdin.read().splitlines()
  blocks = read_guide(lines)
  clock = [0.0] * forks
  n = 0
  print('%d runs in %d blocks, %d forks' % (sum(len(b) for b in blocks), len(blocks), forks))
  for bi, b in enumerate(blocks, 1):
    lims = sorted(set(r['max_dseconds'] / 10 for r in b))
    print('\nblock %d: %d runs, limits %s s, %.1f process-seconds at most'
          % (bi, len(b), ', '.join('%g' % x for x in lims), sum(r['max_dseconds'] for r in b) / 10))
    for r in b:
      n += 1
      f = (n - 1) % forks
      line = '  run %3d  fork %d  start <= %6.1f s  limit %5g s' % (n, f, clock[f], r['max_dseconds'] / 10)
      if showkeys: line += '  ' + short(r)
      print(line)
      clock[f] += r['max_dseconds'] / 10
  print('\nend of the schedule per fork, at most: ' + ', '.join('%.1f s' % c for c in clock))

main()
```
