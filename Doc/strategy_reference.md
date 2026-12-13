# GKC Strategy File Reference

GKC strategy files are JSON files parsed by `Reasoner/guide.c`. They control
one or more proof-search runs: time limits, output flags, clause-selection
heuristics, equality handling, SINE filtering, and answer limits.

Use them with:

```sh
./gkc problem.txt -strategy strategy.json
./gkc problem.txt -strategytext '{"max_seconds":5,"strategy":["negative_pref"]}'
```

For the command-line interface, see `Doc/cli_reference.md`. For the proof-search
architecture behind these settings, see `Doc/ARCHITECTURE.md`.

Unknown top-level settings produce warnings in `wr_parse_guide_section()`.
Unknown strategy names produce warnings in `wr_parse_guide_strategy_set()`.

## Basic Shape

A single-run strategy is one JSON object:

```json
{
  "print_level": 15,
  "max_seconds": 5,
  "strategy": ["query_focus"],
  "query_preference": 1
}
```

A multi-run strategy uses `runs`:

```json
{
  "print_level": 15,
  "runs": [
    {"max_seconds": 1, "strategy": ["unit"], "query_preference": 0},
    {"max_seconds": 1, "strategy": ["negative_pref"], "query_preference": 1},
    {"max_seconds": 5, "strategy": ["query_focus"], "query_preference": 1}
  ]
}
```

`wr_parse_guide_section()` walks object members in JSON order and recurses when
it reaches `runs`. Put shared defaults before `runs` so a selected run can
override them. Settings written after `runs` are applied after the selected run
and therefore override it. Strategy-name arrays only set flags, so a run's
`strategy` adds to flags set by an outer `strategy`; it does not clear them.

A run entry inside `runs` may itself be an array of strategy objects. That
selects the sequential-strategy path, which reuses search state between those
objects. A top-level array is rejected because its intended independent-versus-
sequential meaning is ambiguous; use an object with `runs` instead.

## Automatic Strategy

When no strategy file or strategy text is supplied, `wg_run_reasoner()` calls
`make_auto_guide()` after `wr_analyze_clause_list()` has analyzed the input.
The result is ordinary strategy JSON: it is parsed by the same guide parser as
a user-supplied strategy and then distributed across workers in the same way.

`make_auto_guide()` is implemented in `Reasoner/analyze.c`. It first calls
`make_sum_input_stats()` to form the `sin_*` statistics used for selection. For
an ordinary proof these are the local input statistics. With an attached shared
KB, local-query and KB counts are added, minima and maxima are combined, and
the KB symbol counts are used as estimates for the combined problem. Thus the
automatic guide can differ between proving a file directly and proving the same
query against a preloaded KB.

The generator derives several gates from those statistics:

* `eq` is true when any positive or negative equality clause is present. If it
  is false, the outer guide sets `"equality": 0`, and equality-dependent run
  templates are omitted.
* `ueq` is true only when every clause is a unit equality clause. This selects a
  dedicated unit-equality list of the schedule tables (`make_auto_runs`,
  `Reasoner/makeguide.c`).
* The generated templates gate SINE variants at more than 50 clauses. The
  literal-selection entries below also use SINE on smaller inputs.
* query-preference variants are suppressed when the analyzed role distribution
  makes them unhelpful. In particular, preferences 2 and 3 are gated by the
  presence and polarity of axioms, assumptions, and goals; preference 1 is
  suppressed when goals make up more than two thirds of the local input.
* problems above 500,000 combined clauses start each template at 50
  deciseconds; other problems start at 1 decisecond.

`make_auto_guide()` emits five template blocks. The first uses the initial time
slice, the second multiplies it by 10, and later blocks multiply it by 5. After
the second template block it adds the block of propositional methods (see
`ground_block` below), unless `-addkeys '{"ground_block":0}'` is given. Each
block calls `make_auto_runs()` in `Reasoner/makeguide.c`, which writes the
runs of the block from the tables of `Reasoner/schedule` (see
`Reasoner/schedule/README.md`): combinations of unit/query/hardness
preferences, equality and paramodulation restrictions, rewriting choices, SINE
levels, queue ratios, term weights, and clause limits. The conditions of the
rows omit runs that do not fit the gates above. The generated guide is
an object containing a `runs` array, so normal parallel execution assigns run
indexes round-robin to worker numbers.

The `LTBSPECIAL` internal mode passes `guideparam == 1`. It uses the
`min_strat_timeloop_nr` and `max_strat_timeloop_nr` database-header bounds to
select template blocks and emits quieter output settings. It is not the normal
CLI default-strategy path.

Use `-print 13` or a higher run-printing level to inspect the generated runs.

```sh
./gkc Examples/example1.txt -print 13
```

The exact run list is implementation-specific. Selection and time growth live
in `Reasoner/analyze.c`; the runs and their order live in the tables of
`Reasoner/schedule`.

### The order of the runs, `strategies` and the browser build

Inside each block the runs are ordered by their known proofs: the problems
proved by the text of the run in 180 s tests. A run comes earlier when it has
more proofs in its division and size class at its limit; ties go by the
neighbouring size classes and time slices, then by the same keys in the
division, then in all divisions, then by fewer restricting keys. Runs without
a known proof keep their earlier order after the runs with proofs. A run whose
limit lies in another time slice than its block keeps its position. The 0.1 s
and 1 s blocks start with a few cover rows: together they prove most problems
that any row proves within 0.1 s or 1 s in a test of every run alone. The
sections below say which runs a key adds, not where in the block they stand.

`strategies` (`"all"`, `"default"` or `"strong"`; the default `"default"`,
`"strong"` in the browser build; another value is an error) chooses the rows
of the schedule tables:
- `all`: every row.
- `default`: all rows of the 0.1 s block. In the 1 s block, the rows whose run
  proved a problem of the same division and size class in the 180 s tests,
  and the cover rows. In the 5 s block, also the rows whose run proved a
  problem of the division. All rows of the longer blocks.
- `strong`: the 0.1 s, 1 s and 5 s blocks keep only the proving rows of the
  class and the cover rows. The longer blocks keep the rows that proved a
  problem of the division.

In a size class with fewer than 20 proofs in the tests, the proofs of the
whole division count as the proofs of the class. For FEQ with 10 to 99
clauses, the first three blocks have 158, 153 and 135 rows with `all`. With
`default` they have 158, 55 and 78, and with `strong` 57, 55 and 47. (These
counts leave out the rows of numeric instantiation, at most 2 in each block, which are
`strong` and are written only with the fact `numarith`.) The prop
block and the special block are never cut. The key is read before the input is
parsed, from the guide or with `-addkeys`. The option `-strategies VALUE` sets
it too. `Doc/AUTOMATIC_SCHEDULE.md` gives the exact rules.

With one process, the browser (wasm) build and the native build with
`-parallel 0` or 1 run one run after another. Their schedule has the same
blocks, with a few 1 s rows (and in the browser one 5 s row) moved into the
0.1 s block, and two rows of the 0.1 s block moved to an earlier place, so
that the examples of logictools.org and of the tutorial get fast proofs. A
moved row is `strong`, so `strategies` never cuts it. The browser build has no block of propositional methods and no special
block. Copy a run from a printed schedule with its `max_dseconds`: from half of
its limit on a run keeps only light clauses, so with another limit it is
another search.

For standalone problems with fewer than 1,000 input clauses after
clausification, auto adds the following runs to both the 0.1-second and
1-second template blocks. The tables below show all rows (`-strategies all`);
the default value of `strategies` leaves out the rows of the cut level `all`,
for example r221 and r223 in the FEQ blocks 2 and 3 (`Reasoner/schedule/order.tsv`,
column `keep`). FEQ means equality is present and the input is
outside the unit-equality class. FNE means equality is absent.

| Class | Literal selector | Strategy | `query_preference` | Additional settings |
|---|---|---|---:|---|
| FEQ | `best_negative` | `negative_pref` | 1 | |
| FEQ | `best_negative` | `positive_pref` | 0 | `length_penalty=100` |
| FEQ | `best_negative` | `negative_pref` | 1 | `sine=5` |
| FEQ | `complex_horn` | `query_focus` | 1 | `weight_select_ratio=30`, `depth_penalty=100` |
| FEQ | `best_negative` | `query_focus` | 2 | `sine=1` |
| FEQ | `best_negative` | `query_focus` | 2 | |
| FNE | `first_negative` | `unit` | 0 | `repeat_var_weight=1`, `depth_penalty=100` |
| FNE | `first_negative` | `max_ground_weight` | 0 | |
| FNE | `first_negative` | `query_focus` | 1 | |
| FNE | `best_negative` | `unit` | 0 | |

With fewer than 100 clauses, FNE also gets the `first_negative` unit run
with `query_preference=0`, `var_weight=1`, `repeat_var_weight=1`, and
`depth_penalty=100` in both blocks. FEQ also gets the first table entry in
the 5-second block when it has fewer than 100 clauses.

Ordinary FEQ auto also includes the following runs at every input size.
Above 500,000 clauses, the 0.1- and 1-second entries in this table precede
the first 5-second template block.

| Slices (seconds) | Literal selector | Strategy | `query_preference` | Additional settings |
|---|---|---|---:|---|
| 0.1 | `fewest_inferences` | `negative_pref` | 2 | `depth_penalty=50` |
| 0.1 | `fewest_inferences` | `negative_pref, hornpref, max_weight` | 0 | `length_penalty=100`, `depth_penalty=100`, `max_depth=2` |
| 0.1, 1, 5 | `single_best` | `negative_pref, prohibit_nested_para, prohibit_unordered_para, prohibit_deep_para` | 0 | |
| 0.1, 1, 5 | `fewest_inferences` | `negative_pref` | 0 | `weight_select_ratio=100`, `depth_penalty=100`, `length_penalty=100` |
| 0.1, 1 | `single_best` | `query_focus, prohibit_nested_para` | 1 | `weight_select_ratio=100`, `var_weight=70`, `repeat_var_weight=70`, `length_penalty=100` |
| 0.1, 1, 5 | `fewest_inferences` | `negative_pref` | 1 | |
| 0.1, 1, 5 | `single_best` | `negative_pref` | 0 | |

Ordinary FNE auto adds the generic `fewest_inferences` run with `negative_pref`
and `query_preference=1` once at 0.1 seconds, at every input size.

### `ground_block`: a block of propositional methods in the schedule

The automatic schedule has a block of runs with propositional methods. The key
`ground_block` is read from `-addkeys` before the schedule is made
(`Reasoner/rmain.c`); `-addkeys '{"ground_block":0}'` gives the schedule
without the block. The block is not in a strategy file or text, not in the
schedule of the LTB mode, and not with a shared KB (`-usekb`): a check run reads
the clause list of one database.

* 1 (the default): the block stands after the runs of the second block of the
  schedule (1 s per run; longer for a problem of more than 500,000 clauses)
  with 5 s per run.
* 0: no block.
* 2 (a test form): the schedule holds the block alone. A process with no run
  left stops without a search of its own; a fork then exits without a proof.
  A larger value counts as 2.

The runs of the block depend on the class of the problem, decided after the
clausification (`make_ground_block` in `Reasoner/analyze.c`):

| class | runs |
|---|---|
| unit equality | the trigger check from the ground clauses (`ground_match` 5, `ground_trig_noskolem` 1, `ground_trig_order` 1, `ground_seed_ground_only` 1, `ground_eq_res` 1), then trigger matching modulo the closure from one instance of every clause (`ground_match` 5); both with `ground_inst_cap` 1000 |
| no function symbols (no function symbol of arity 1 or more in any clause, Skolem functions included) | the trigger check; the grounding over the reachable atoms (`ground_match` 7, cap 3,000,000); the grounding with all constants in stages (`ground_stages` 1, cap 3,000,000) when the estimated full grounding is at most 3,000,000 ground clauses; without equality also Inst-Gen with dismatching constraints (`instgen` 3, `instgen_dismatch`, `instgen_group`, `instgen_drop_replaced`) |
| equality with function symbols | the trigger check with `ground_inst_cap` 64 (the default) and with 1000, then with the wider trigger rules (`ground_trig_noskolem` 2, `ground_trig_multi` 1), then with 64 and `ground_check_reverse` 1 |
| no equality, with function symbols | no block |

Every check run has `ground_check_run` 1, `ground_cc` 1, `ground_sat` 20,
`ground_sat_input_only` 1 and the order `freq_question_assumption_rest`. The
estimated size of the full grounding is the sum over the input clauses of
C to the power of the number of variables, with C the number of constants of
the list of the grounder (1 when there is none). When the block has a check
run, the input clauses are copied before the forks (one record per clause of
two or more literals, with the history of the clause, so that a proof prints
it as the input clause), and every check reads the copies: a search sorts the
literals of a clause that it picks in place, and a check after a search in
the same process would otherwise read another order. A check run prints one
line from print level 16 (above the default of `-tptp`):
`% ground_check_run: run N, fork F: ...` with the ground clauses, the rounds,
the time and the result.

### `ground_check_run`

`ground_check_run` 1 in a run: the run is a check of the input clauses and no
search. The check runs in the process that gets the run, from an empty state
(the closure, the matcher, the tables and sources of the matching and the
copies of `ground_eq_res` are reset before and after it), and the clauses are
not loaded for a search. Its deadline is the earlier of `ground_sat_input_ms`
and the limit of the run, both from the start of the run. A proof ends the run
with the result of a proof; otherwise the run ends without one. The block of
`ground_block` uses it; it can be given in any strategy.

`ground_check_all` 1 (a test key, default 0): a check run that finds a proof
prints its line (`% ground_check_run: ... proof`) and ends without the result
of a proof, so the next run of the schedule follows. With `-addkeys` and a test
form of `ground_block` every run of the block runs on a problem, for a count of
the proofs of each run.

## Time Limits

### `max_seconds`

Maximum seconds for the current strategy run. `0` means no per-run limit.

If nonzero and below 2, GKC enables `use_strong_unit_cutoff` for that run.

### `max_dseconds`

Maximum deciseconds for the current strategy run. `0` means no per-run limit.

If nonzero and below 20, GKC enables `use_strong_unit_cutoff` for that run.

### `total_seconds`

Total seconds across all runs. This sets `g->max_seconds`.

### `total_dseconds`

Compatibility alias for `total_seconds`. A positive value is divided by 10 and
rounded upward, so values 1 through 10 become one second, 11 through 20 become
two seconds, and so on. If the same strategy object contains `total_seconds`,
that key takes precedence regardless of JSON property order.

This alias does not provide a subsecond total deadline. Use `max_dseconds` for
a subsecond per-run CPU-time limit.

The command-line `-seconds` option also sets a total search limit in the local
DB header before strategy parsing.


Strategy time checks use the C `clock()` value, so these limits measure process
CPU time rather than wall time. On Unix, the separate CLI `-seconds` limit also
installs a wall-clock `alarm()` deadline.

## Work Limit

### `max_given`

Maximum number of given clauses for one strategy run. `0`, a negative value, or
a missing key means no limit. The default in `wr_glb_init_simple()` is `0`.

At the top of each loop iteration, `wr_genloop()` compares
`g->stat_given_used` with the limit. When the count has reached the limit, the
run ends with the same return value (`2`) as a run that reaches a time limit.
The statistics of `-print 15` appear as after a time limit. A proof found
during the inferences of the last allowed given clause is still reported.

`stat_given_used` counts the clauses that `wr_add_given_cl_active_list()`
activates. A partial hyperresolution clause taken from `hyper_queue` does not
increase it.

The key works at the top level of a strategy and inside one entry of `runs`,
like `max_seconds`. Use it for fixed-work runs: with `-parallel 0` and no time
limit, two runs of the same binary on the same input do the same search on every
machine. Do not combine it with `max_seconds` or `max_dseconds` for such
comparisons, because those keys make the search time dependent.

```sh
./gkc problem.p -parallel 0 -strategytext '{"strategy":["unit"],"query_preference":0,"max_given":5000}'
```

### `strong_cut`

`1` switches the strong unit cut on and `0` switches it off. The strong
cut removes a literal of a derived clause when a stored unit clause of the
opposite sign matches it (or unifies with it, when the clause has at most
one literal with variables). A missing key means the rule of gkc: the cut
is on when `max_seconds` is under 2 or `max_dseconds` is under 20, as in
the first two iterations of the automatic mode. With `1` the lookup of
the cutting unit uses an index of the stored unit clauses (a tree of their
atoms); otherwise it walks the lists of the hashes of the first symbols, as
before. Both give the same cuts.

### `unit_variant_hash` (experimental)

`1` lets a stored unit clause cut or subsume a literal that is a variant of
it, also when the variables have other numbers. The tables of the unit
cut and the unit subsumption then hash a literal with its own variable
numbering (the first variable of the literal is 1, the second 2) and test a
hit as equality under a renaming. `0` or a missing key keeps exact term
equality; this is the default. The double cut and the tables of an
attached KB keep the hash of today.

### `para_into_ordered`

The default is `2` (also when the key is absent). `1`: paramodulation with an equation of an active clause into the given
clause is done only when the replaced side is not the smaller one in the
term ordering after the unification, as paramodulation from the given
clause does today. The test is made only for a side of an unorientable
equation; the side of an oriented equation always passes it. `2`: also the
test of the "into" literal, in both directions (from the given clause and
into it): when the term that is replaced lies in a side of an equation
literal, that side must not be the smaller one after the unification. The
counters `stat_para_from_order_skip` and `stat_para_lit_order_skip` give the
steps left out by the two tests. `0`: neither test; the "into" direction
tests the ordering only before the unification (the default of gkc until
2026-11-29). `3`: as `2`, but the test of the "into" literal is left out when
that literal is a ground negative equation of a unit clause (in a
unit-equality problem: the goal and the clauses derived from it), so that
both sides of such a goal can be rewritten by paramodulation. With `3` the
statistics print `stat_ground_neg_unit_eq_kept`, the kept derived clauses that
are ground negative unit equations, and `stat_para_lit_exempt`, the steps into
such a literal made without the test; `stat_para_lit_exempt_new` counts those of
them that the test of `2` would have left out. The key has no effect with `query_focus`,
where the ordering is off, unless `sos_ordering` is `"full"` (see `sos_ordering`).

### `demod_derived`

On by default: every derived clause (resolution, factoring, paramodulation)
is rewritten with the demodulators right after it is built, before the unit
cuts, the subsumption and the weight check. A missing key or `1` means this. Rewriting is innermost first
and goes on until no demodulator applies. In a positive unit equation the
top of a side is not rewritten by a demodulator that matches it by a
renaming. A rewritten clause lists its demodulators as extra parents of its
derivation step. Partial results of hyperresolution, instance generation
and unit propagation are not rewritten. `0`: only the picked clause is
rewritten. No effect with `query_focus` (unless `sos_ordering` is `"full"`), which has no demodulators, in a
32-bit build, which has no tree of the demodulators, or in a run where the
tree failed. With an attached KB, the demodulators of the KB rewrite a
derived clause through their lists.

### `demod_unoriented` (experimental)

`1`: a positive unit equation whose sides the ordering does not compare,
for example `f(X,Y) = f(Y,X)`, is used for rewriting as well. Both sides go
into a second tree of the demodulators, each with the other side as its
right side; a side is not filed when the other side has a variable that it
does not have. A side rewrites a term only when the term is greater than the
other side under the bindings of the match, and never by a renaming. The
oriented demodulators are tried first. The equation stays in use for
paramodulation, and a rewrite lists it as a parent in the proof. Once such
an equation is filed, the rewriting of derived clauses rebuilds each
literal in full (the one-pass form looks only at the oriented ones). `0` or
a missing key: such an equation is not used for rewriting. No effect with
`query_focus`, in a 32-bit build, or for a constant.

### `avatar` (experimental, default 0)

Set `avatar` to `1` in a strategy. The automatic schedule has six AVATAR runs
for first-order problems (`Doc/AVATAR_AND_SPLITTING.md`).
gkc splits eligible given clauses into variable-disjoint components and uses
an incremental PicoSAT model to select components. Simplification requires
the simplifier's branch assumptions to be a subset of the target's. Search
retires clauses whose assumptions cease to hold and keeps unconditional
clauses available across model changes. The TPTP proof includes component
definitions, guarded first-order inferences and the reconstructed
propositional refutation.

This mode uses core resolution, factoring, paramodulation, subsumption,
demodulation and basic unit cuts. `wr_avatar_methods_off` (`Reasoner/rmain.c`)
turns off for the AVATAR run: ground SAT and the ground check, ground
joinability, propagation and unit propagation, `propgen` and Inst-Gen,
numeric instantiation (`arith_instantiation`, also with `-arith on`),
unit back subsumption, unit-resulting resolution (unless `avatar_simp` bit
4), the strong cut, the double cut, unoriented demodulation, the matched unit
cut and unit subsumption (unless `avatar_simp` bit 1), `demod_source`, and
hyperresolution.

AVATAR needs a TPTP proof print (`-tptp`, or `print_tptp` 1). Without it, or
with JSON output, answer literals, a shared KB or a sequence of run parts, the
key `avatar` is set to 0 without a warning, and the run is an ordinary run.

The following keys change the AVATAR run. Each is `0` (default) or `1`,
except `avatar_simp`. Without the key `avatar` they have no effect. The
line `% AVATAR options` at the end of a run shows their values and counts.

* `avatar_split_keep`: a clause is split when it is kept (an input clause
  when it is stored), not only when it is picked. The count is `kept splits`.
* `avatar_cond_reduce`: a unit cut, a double cut or a rewrite may use a
  clause whose branch assumptions are not a subset of the target's. The
  result gets the union of both assumption sets (count `joins`). The
  unreduced clause is not kept. This loses completeness: when the model
  drops an assumption of the reducer, the result is retired and the
  original is gone. Subsumption keeps the subset test.
* `avatar_kept_reduce`: a kept clause that is not yet picked may cut,
  rewrite and subsume. Without the key only a picked clause may.
* `avatar_simp`: bits of simplifications that the key `avatar` switches
  off, switched on again under the assumption test. `1`: the matched unit
  cut and unit subsumption (`unit_cut_match`, `unit_subsume_match`). `2`:
  the double cut. `4`: unit-resulting resolution (`unit_resulting_resolution`
  as set by the guide); the result gets the union of the assumption sets of
  all its parents. The value is `0` to `7`.
* `avatar_min_model`: after each SAT call a component whose value the model
  would change is asserted only when a SAT clause has no other true
  literal. An unasserted component gives no clause (count `unasserted`).

### `clause_split` (experimental, default 0)

Splitting by new predicates, without a SAT solver. A clause whose literals
fall into two or more parts that share no variable, at least two of them
not ground, is replaced by new clauses:

* the clause of names `~n1 | ... | ~nk | G`, where `G` holds the ground
  literals of the clause;
* for each part `L` named for the first time, the definition clause
  `n | L`.

A name `n` is a new propositional symbol `gkc_split_K`, defined as
`n <=> ~(! [X] : L)`. A part equal to an earlier part up to the names of
its variables gets the earlier name; its definition clause is not added
again. A positive name is not resolvable while its clause has a literal
that is not a name; when this leaves no resolvable literal, every literal
that is not a name is resolvable.

`1` splits the input clauses, `2` also the kept derived clauses, `3` the
input clauses and the picked clause. With `3` a picked clause is split after
its simplification and subsumption check and before its inferences. It makes
no inferences itself, and the new clauses go to the pick queues. When E has
splitting on, it splits in the same place; E's option `--split-aggressive`
also splits new clauses, as `2` does. The key needs `avatar` `0` (otherwise
it is set to `0`) and a TPTP proof print. It
switches no other key off. The proof prints each definition as an
introduced definition and the steps `split_definition` and
`split_clause`. The statistics line `% clause_split` gives the count of
splits, names and reused names.

`clause_split_ground` (default 0): with `1` and `clause_split`, a clause
with exactly one part that is not ground and at least one ground literal
also splits, into `n | L` and `~n | G`. A clause of ground literals only
never splits.

### `back_demod` (experimental)

Backward demodulation. `1`: a picked positive unit equation `l = r` with
`l > r` in the term ordering rewrites the active clauses that contain an
instance of `l` (a match: no variable of the active clause is bound). The
step runs right after the picked clause becomes active and before its
inferences, also with `prohibit_nested_para`; not in the end game. Each
rewritten clause is removed from the active clauses, and its rewritten form
is derived as a paramodulant from `l = r`: it gets the rewriting with all
demodulators, and the unit cuts and the unit subsumption by the active
units only (a kept clause that is not active never subsumes it). A kept
rewritten form goes to a queue of its own that is picked before the other
queues, so it is active again at the next pick. The limits of the search
(weight, size, depth, length, the queue limits, the time-dependent limits
and the literal selection) do not drop a rewritten form; when a hard limit
(a full buffer, the time limit, the hard size and depth limits) drops it,
the clause is not removed. A negated goal that becomes `s != s` gives a
proof at once. `2`: also an equation whose sides the ordering does not
compare, when the instance of `l` is greater than the instance of `r`. `0`
or a missing key: off. Another value is an error.

The terms of every literal of the active clauses are filed in an index of
their own (Reasoner/backdemod.c): a term is filed under its ground hash, and
under (symbol, arity) with the tops of its first and second arguments and
with equal first two arguments; a query walks one bucket and filters by
size, depth and symbol masks. A removed clause no longer takes part in
resolution, paramodulation, rewriting, subsumption, unit and double cuts,
or unit propagation; the walks of the local hash lists unlink its nodes.
A positive unit equation `u = v` whose whole side is matched by a
renaming is removed only when the matched side is the smaller side or the
other side is greater than the instance of `r` (the encompassment
condition). For a clause of more literals the maximality of the literal is
not tested. With `prohibit_deep_para` only terms at depth 1 and 2 are
rewritten. The counters `stat_bd_*` show the work.

### `ground_join` (experimental)

Ground joinability of positive unit equations (Reasoner/gjoin.c). `1`: a
picked positive unit equation `s = t`, after its simplification and the
subsumption test, is discarded when its two sides join for every ground
substitution. `2`: as `1`, and also a derived positive unit equation before
it is kept, after the weight and queue limits (a rewritten form of
`back_demod` too, which then counts as redundant). `0` or a missing key:
off. Another value is an error. No effect under `"term_ordering":
"weight_lex"`, after a failure of the tree of the demodulators, or before a
demodulator or an unorientable equation is filed.

The test covers all ground substitutions with the orders of the variables
of the equation: every order of them, ties included (3 orders for 2
variables, 541 for 5). For an order, the variables of equal rank are merged
into one, and the term ordering compares terms for every ground
substitution that agrees with the order: a variable against a variable by
its rank; a term that is not a variable is greater than a variable `x` when
it contains a variable of rank at least that of `x`; a variable is not
greater than a term that is not a variable; for KBO the variable condition
compares the occurrences of the variables of each rank and above. Both
sides are then rewritten with the oriented demodulators and with the
oriented instances of the unorientable active equations under this
comparison. The unorientable equations are filed in the second tree of
`demod_unoriented` also when that key is off; only the test then uses them,
and the rewriting of the run does not. A step at the top of a side whose
arguments did not change, by an instance `u = r` of an equation, is allowed
only when the instance is smaller than the tested instance `u = v`: `v > u`,
or `v > r`, or the side before the merge of variables is a proper instance
of the left side of the equation (not a renaming); a match by a renaming is
never used there, and a constant side is not rewritten at its top. The
order passes when the two normal forms are equal; the equation is
discarded when every order passes. The orders are tried in this sequence:
all variables different (in the order of their first occurrence), then all
variables equal, then the others; the test stops at the first order that
fails.

Limits: an equation with more than 5 variables, or with a side of more than
2048 symbols, is not tested; the test of one equation stops after 10000
rewrite steps over all its orders, and the equation is then kept. The
orders do not compare a variable with a constant, so an equation whose join
depends on such a comparison is kept. Nothing of a test is written to a
clause, a tree or a cache. The counters `stat_gj_*` are printed with the
key on: the tests and the discards at the two places, the orders, the
rewrite steps, the equations over the limits, the tests ended by the step
budget, the top steps allowed by each of the three conditions, and the time
of the tests in microseconds. The counters `stat_gj_bound`, `stat_gj_norank`
and `stat_gj_nontree` count events that must not occur and are 0.

Use the key together with `"demod_unoriented": 1`. Without that key, the
rewriting of the run does not apply the unorientable equations, but the
test does. The test then discards equations whose join needs a step by an
unorientable equation, and the search loses these equations as
demodulators. In a measurement on unit equality problems, the key alone
lost more proofs than it gained in the automatic schedule.

### `demod_source` (experimental)

When a positive unit equation that the term ordering orients becomes a
demodulator. `1` or a missing key: when it is picked (activated), as
before. `2`: when it is kept, and an input equation when it enters the
queues; the picked clause is then not rewritten with its own entry and is
not filed a second time at its activation. The key is independent of
`demod_derived`. No effect with `query_focus`, unless `sos_ordering` is `"full"`.

### `tree_compress`

`1` or a missing key (the default in a 64-bit build): the discrimination
trees of the demodulators and of the full unit cut and subsumption have
compressed paths: a node holds the run of symbols that every stored term
below it shares, and a new term splits that run where it differs. The
lookups give the same answers in the same order; the trees are smaller and
their inserts cheaper. `0`: one node per symbol, the default until December
2026 and in a build without the trees.

### `unit_cut_match`

`1` or a missing key (the default in a 64-bit build): a literal of a derived
clause is cut when a stored unit of the opposite sign matches it, that is,
the unit is equal to the literal or more general (the unit `p(X,a)` cuts
`-p(b,a)`). An equality literal is matched in both orders of its sides. The
unit tables are asked first; the units are also kept in a discrimination
tree per sign, which finds what the tables miss. The unit is a parent of the
derivation step. `0`: only an equal literal (a variant with
`unit_variant_hash`) is cut, the default until December 2026 and in a build
without the trees (32-bit, or `-DGKC_NO_TERM_INDEX`). With `1` the picked
clause is also cut by the tree, after the tables. The units of an attached KB
are not in the tree. `2`: the tree in
place of the local unit tables, for the derived clauses and at the pick:
every stored unit that matches a literal cuts it, found by the tree alone.
The tables of an attached KB are still asked, and when a tree has failed (no
memory), only the local tables answer, as with `0`.

### `unit_subsume_match` (experimental)

`1`: a derived clause is dropped when a stored unit of the same sign matches
one of its literals (with `forward_subsume_derived`, as for the unit
tables). Independent of `unit_cut_match`. `0` or a missing key: only an
equal literal (a variant with `unit_variant_hash`), as before.

### `pick_full_simplify`

`1` or a missing key (the default in a 64-bit build): the picked clause is
simplified in full before it becomes the given clause. It is cut also by a
stored unit that is more general than a literal (the unit tree, after the
unit tables), and a picked fact clause that a negative unit covers gives the
empty clause. The simplification is repeated until it changes nothing (at
most 8 rounds). The subsumption of the picked clause by the active clauses
is as before. The key fills the unit trees itself, so it needs no
`unit_cut_match`; which units the trees hold is set by `unit_tree_units`.
`0`: the picked clause is rewritten and cut only by an equal unit (the unit
tables), once; the default until December 2026 and in a build without the
trees. When the unit trees stop during a run (a failed allocation), the
run goes on with the unit tables.

### `unit_tree_units`

Which units the unit trees hold (the trees of `unit_cut_match`,
`unit_subsume_match` and `pick_full_simplify`). `1`: every kept unit, filed
when it is kept; the default until December 2026. `2` or a missing key: only
the active units, filed when their clause becomes active; a passive unit
then cuts and subsumes nothing through a tree (the unit tables still find an
equal unit). No effect without one of these three keys.

A 32-bit build (wasm) and a build with `-DGKC_NO_TERM_INDEX` have no unit
trees, and keep the earlier defaults of the four keys `tree_compress`,
`unit_cut_match`, `pick_full_simplify` and `unit_tree_units`.

### `term_ordering`

The term ordering of the equations (`wr_order_eqterms`, Reasoner/order.c). It
decides which side of an equation rewrites and which sides paramodulation
uses; the literal selections that look for maximal literals (for example
`"superposition"`) compare the literals with it.
`"kbo"` (the default, also when the key is absent): the Knuth-Bendix
ordering. `"weight_lex"`: the ordering of gkc until 2026-11, the same weights
and precedence, but at equal weights a lexicographic order without weights
decides. Both give every symbol, constant and variable the weight 10; the
precedence is the number of fields of a term, then the `gint` of the symbol
(the larger `gint` is the smaller symbol). `"lpo"`: the lexicographic path
ordering over the precedence of `term_precedence`, with the arguments
compared from the left (the comparison of Vampire's LPO). Without
`term_precedence` and `kbo_scheme` its precedence is `"invfreqconstmin"`. One
comparison stops after a recursion depth of 1000 or after 50000 steps and then
gives "neither side greater"; for every user of the ordering that result
allows more inferences, never fewer. Another value is an error of the
strategy.

### The keys of the clausification: `cnf_naming`, `cnf_pure`, `cnf_pred_elim`, `cnf_eq_res_del`

The input is clausified before the search, once. These four keys are read
before the input is parsed: from the top level of `-strategytext`, of a
strategy file (`-strategy`), and of `-addkeys`. In the sections of a run they
have no effect. When absent, `cnf_naming` is 24 and `cnf_eq_res_del` is 1, and
the other two are off; an explicit 0 turns either default off. Another value is
an error of the strategy. The kb commands (`-readkb`, `-readwritekb`, `-usekb`)
read none of the keys read before the parse, and they keep `cnf_naming` and
`cnf_eq_res_del` at 0. (`-usekb` reads the strategy of its runs.)

* `cnf_naming` N (a number; default 24; 0 off): the definitional clausification. Before
  the negation is pushed in, gkc estimates the number of clauses of each
  subformula and of its negation (a conjunction adds them, a disjunction
  multiplies them, an equivalence `A <=> B` gives `nA*pB + pA*nB`). When a
  count that the context multiplies is above N, the part with the largest
  count is replaced by a new predicate `$dfK` of its free variables, with a
  definition of one direction for a positive position, the other for a
  negative one, and both under an equivalence. Equal parts (up to the names
  of the variables) share one definition. With the key, tautologies and
  repeated literals are removed from the clauses. E's default threshold is 24. In a TPTP proof a definition prints as its own
  formula, `fof('a_$dfK', definition, (d <=> part),
  introduced(definition,[new_symbols(definition,[$dfK])]))`, printed only when
  a step of the proof uses it, and the clausification steps of the formula `a`
  that use it cite it.
* `cnf_pure` 1: a predicate that occurs with one sign only in the input
  clauses makes every clause with it removable; repeated until none. Not
  for the equality predicate, answer literals (`$ans`) and built-in
  predicates (a name starting with `$`, other than a definition `$df`), and
  not with an attached KB.
* `cnf_pred_elim` 1: bounded predicate elimination. A predicate is replaced
  by all its resolvents when no clause has it twice, no resolvent is empty,
  and neither the number of clauses nor the number of literals grows. Only
  for a problem without an equality atom and without arithmetic (a number or
  a built-in function symbol); not for a predicate of a question (a clause
  with an answer literal), not with an attached KB; the exclusions of
  `cnf_pure` hold too. A resolvent has at most 30 literals (`PE_MAXRESLEN`). `2`: also for a problem with equality: a resolvent then
  gets the disequalities `si != ti` of the arguments that are not bound.
  A resolvent prints in a proof as a resolution step from its two parents.
* `cnf_eq_res_del` 1 (the default; 0 off): equality resolution with deletion. In an
  input clause the first literal `X != t` with the variable `X` not in `t` is
  removed and `t` is put for `X` in the other literals; this repeats until no
  such literal is left. It runs after the clausification, before `cnf_pure`
  and `cnf_pred_elim`. A clause of one such literal (`X != c`) and a clause
  with an answer literal stay. Each step prints in a proof as a
  `reflexivity` step from the clause before it, with the role of the input
  clause.
* `cnf_neg_eqv` 1 (test switch, default 0): a negated equivalence
  `~(A <=> B)` becomes `(A | B) & (~A | ~B)`, with no disjunction of
  conjunctions for the distribution. Read before parsing, as the keys above.
* `cnf_def_onedir` 1 (test switch, default 0): a definition of the older
  definition code (`wr_clausify_makedef`, used only with `cnf_naming` 0) gets
  only the clauses `~def | part` (one direction, as by Plaisted and
  Greenbaum); `def | ~part` and its nested definitions are left out. With
  `cnf_naming` above 0 (the default 24) the switch has no effect. The proof
  print keeps the equivalence of the definition. Read before parsing.

### The goal and equality run keys: `eq_unfold`, `flatten_goal`, `ineq_split`

Run keys, off when absent (0): a key of a run, else of the top level, else 0
(`-addkeys` puts a key into every run). With an attached KB, without an
equality atom, or with arithmetic (`wr_cnf_has_arith`), `eq_unfold`,
`flatten_goal` and `ineq_split` do nothing. Before the forks, gkc makes once, for each
triple (`eq_unfold`, `flatten_goal`, `ineq_split`) of the runs, a clause list of its own (a copy of
the clause list, unfolded, then flattened); a run takes the list of its pair,
the other runs the clause list of the database, which stays as it was
(`Reasoner/eqpreproc.c`). The analysis of the clauses and the automatic
schedule see the clause list of the database. SInE (`sine`, and the SInE
order of a problem of 100 to 10000 clauses) computes its values on the clause
list of the database; a clause of the list of a run takes the value of the
clause it comes from, a definition `t = $gfK` the value 1 of a goal clause. The
ground step (`ground_sat`, the checks of `ground_block`) reads the clause list
of the database and its copies made before the forks, also in a run with such a
list. The term ordering of `kbo_scheme` counts the symbols of the list of the run. With `-print 16` a line gives
the counts of each pair. With `-clausify` the keys of the top level change the
printed clauses (not with `-json`, a line gives the counts).

* `eq_unfold` 1: a positive unit equation `f(X1,...,Xn) = r` of an axiom or an
  assumption is a definition of `f` when the `Xi` are distinct variables,
  every variable of `r` is one of them, `f` does not occur in `r`, `f` has the
  arity n and is no predicate everywhere, and `r` has at most 20 nodes more
  than `f(X1,...,Xn)`. An equation `c = d` of two constants is a definition of
  `c`. A definition whose symbol occurs in no other clause is removed.
  Otherwise every occurrence of `f` in the other clauses is replaced
  (bottom-up) by `r` with the arguments put for the `Xi`, and the definition
  is removed; only when every occurrence can be replaced (occurrences times
  growth at most 200, each clause at most 2000 nodes). A rewritten clause
  prints in a proof as a `simplify` step from the clause and the definition
  and keeps its role; one with a literal `t = t` is removed. The passes repeat
  (at most 16) while a definition applies; not for more than 20000 clauses.
* `eq_unfold` 2: as 1, and: no definition with n at least 2 whose right side
  is `h(...)` with the binary `h` also at the top of an argument (a curried
  application spine, rule A); growth at most 10, occurrences times growth at
  most 40, at most 50 clauses rewritten by one definition (rule B); at most
  500 clauses rewritten in all (rule C).
* `flatten_goal` 1 or 2: each ground compound subterm `t` of a goal clause (a
  negated conjecture without an answer literal) gets a new constant `$gfK`
  and the axiom `t = $gfK`, bottom-up; equal subterms share one constant; at
  most 2000 definitions. 1 (E's goal definitions): the goal clauses stay.
  2 (Twee's flattened goal): the goal clauses are also folded, each a
  `simplify` step from the goal clause and its definitions. A definition
  prints in a proof as `cnf(N, definition, (t = $gfK),
  introduced(definition,[new_symbols(definition,[$gfK])]))`. With
  `query_preference` its initial weight is that of an assumption (its role
  stays axiom). With `conj_sym_weight`, the query symbols of such a run are
  those of the clause list, those of the goal and assumption clauses of its
  list, and the new `$gfK`.
* `ineq_split` K (a number, 0 or more; 0 off): when the goal is one unit
  clause `s != t` (a negated conjecture, the only goal clause, no answer
  literal) and a side is ground with at least K symbols (a symbol, a constant
  and a variable count one each), the goal is replaced by two units `p(t)` and
  `-p(s)` with a new predicate `p` (named `ineq_splitN`, N the first number
  not in use). `t` is the ground side; when both sides are ground, `t` is the
  larger by symbol count, the first side at a tie. Both units keep the role of
  the goal, so `query_preference`, `conj_sym_weight` and the set of support
  treat them as the goal, and SInE gives them the value 1. A proof prints the
  definition of `p` as two clauses with the role `definition`,
  `-p(X) | X = t` and `p(X) | X != t`, each with
  `introduced(definition,[new_symbols(definition,[p])])`; `p(t)` prints as a
  `simplify` step from the second, `-p(s)` as one from the goal and the first.
  The two definition clauses are not in the search. The split runs after
  `eq_unfold` and before `flatten_goal`: with `flatten_goal` the ground
  compound subterms of `p(t)` and `-p(s)` are folded as those of any goal
  clause. The test of the "into" literal of `para_into_ordered` does not apply
  to `p(t)` and `-p(s)` (no equation), so paramodulation may rewrite both. The
  statistics print `stat_ineq_split`: 1 when the goal of the run was split.
  Not read by `-clausify`.

### The key `eqpre_auto`: `eq_unfold` and `flatten_goal` in the automatic schedule

`eqpre_auto` 1 (the default; 0 off) is read before the input is parsed, from
the top level of a strategy text or of `-addkeys`. It changes only the
automatic schedule (`make_auto_guide` in `Reasoner/analyze.c`); a strategy of
`-strategy` or `-strategytext` with runs keeps its runs, and `-clausify` prints
the same clauses. It applies only with equality, without arithmetic, without an
attached KB and not in the LTB mode.

* Unit equality: `eq_unfold` 2 on every run. When a goal
  clause has a ground compound subterm, also `flatten_goal` 2 by the input
  clause count: up to 5 clauses, 4 more runs with `flatten_goal` 2 in each
  iteration; 6 to 15 clauses, `flatten_goal` 2 on every run and 4 runs
  without it; 16 clauses and more, 6 more runs with `flatten_goal` 2 (the last
  two only in the first three iterations).
* Other problems with equality and under 50 input clauses, when a goal clause
  has a ground compound subterm: `flatten_goal` 1 on every run of the
  iteration (not on the runs of `ground_block`). This also holds in the wasm
  build.
* Nothing changes for 50 input clauses and more, or without a ground compound
  goal subterm (unit equality still gets `eq_unfold` 2).

### The key `lpo_auto`: runs with LPO in the automatic schedule

`lpo_auto` 1 (the default; 0 off) is read before the input is parsed, from the
top level of a strategy text or of `-addkeys`, like `eqpre_auto`. It changes
only the automatic schedule (`make_auto_guide` in `Reasoner/analyze.c`,
`make_auto_runs` in `Reasoner/makeguide.c`); a strategy with runs keeps its runs.
With `lpo_auto` 0 the unit equality schedule keeps the three LPO runs of the
block of `back_demod_auto` 1 (the default; see below) and the two LPO runs of
`gj_auto` 1 (the default; see below).
It applies only with equality, without an attached KB, not in the LTB mode and
not with `ground_block` 2. For unit equality and under 50 input clauses the
runs keep the default ordering KBO and runs with `term_ordering` `lpo` (one of
the precedences `unary_first`, `arity` or `invfreqconjmax`) are added; from 50
input clauses on (not unit equality) LPO with `arity` is the ordering of the
runs, with a backup block of KBO runs:

* Unit equality: 8 runs (9 with `sine` 1 from 10 input
  clauses) in each of the first two iterations, 4 in the third, 2 later. They
  get the keys `eq_unfold` and `flatten_goal` of `eqpre_auto` as the other runs.
* Other problems with equality under 50 input clauses: 5 runs (6 with `sine`)
  in each of the first two iterations, 3 (4 with `sine`) in the third, 2 later; mostly
  with the precedence `arity`, two with `invfreqconjmax`, and one with
  `unary_first`.
* Other problems with equality and 50 input clauses or more: the runs of the
  schedule (also the runs of literal selection) have `term_ordering` `lpo` with
  `term_precedence` `arity`. Each iteration also has a backup set of KBO runs (`"term_ordering":"kbo"`: `hardness_pref`,
  `negative_pref`, and in the first three iterations `query_focus` or `unit`
  and with `sine` a run of `hardness_pref` with `sine`) and, in the first two
  iterations, two runs of LPO with `invfreqconjmax`.
* Nothing changes without equality.

With `-addkeys` a key of a run is replaced: `-addkeys '{"term_ordering":"kbo"}'`
turns the LPO runs into KBO runs that keep their `term_precedence`, which then
sets the precedence of KBO.

### The key `back_demod_auto`: backward demodulation in the unit equality schedule

`back_demod_auto` (0 or 1; the default 1; 0 turns it off) is read before the
input is parsed, from the guide or with `-addkeys`; another value is an error.
It changes only the automatic schedule of unit equality problems (not with a
KB, not in the LTB mode, not with `ground_block` 2); other schedules stay as
they are.

With `1` the runs of the schedule have `"back_demod": 1`, and each iteration
also has runs with `"back_demod": 0`. In every iteration these are two `unit`
runs: KBO, and LPO with `unary_first`. In
the first three iterations there are four more runs: KBO with `var_weight`, LPO
with `arity` and `weight_select_ratio` 2, LPO with `unary_first` and
`prohibit_deep_para`, and `query_focus`. The KBO `unit` runs of this set get
`"flatten_goal": 2` when the keys of `eqpre_auto` do not give it (the small
and the large problems of `eqpre_auto`). The three LPO runs of this set stay
with `lpo_auto` 0; a unit equality schedule without LPO runs needs
`{"lpo_auto":0,"back_demod_auto":0,"gj_auto":0}`.

With `-addkeys` a key of a run is replaced: `-addkeys '{"back_demod":0}'` turns
every run of the schedule into a run with `back_demod` 0. The key `back_demod`
itself keeps the default 0: only this schedule turns it on.

### The keys `long_auto` and `gj_auto`: longer runs and runs with `ground_join` in the unit equality schedule

`long_auto` and `gj_auto` (0 or 1; the default 1; 0 turns a key off; another
value is an error) are read before the input is parsed, from the guide or with `-addkeys`, like
`lpo_auto`. They change only the automatic schedule of unit equality problems
(not with a KB, not in the LTB mode, not with `ground_block` 2), and only its
second iteration, whose runs have the limit `max_dseconds` 10 (1 s). The new
runs at five times the limit keep the places they had before the order by
known proofs, because their limit lies in another time slice than the
iteration; the first run of `gj_auto` is ordered with the other runs. Their texts are fixed: the keys of `eqpre_auto` and `back_demod_auto` are not
put on them.

* `long_auto` 1: one run at five times the limit of the iteration:
  `{"strategy":["unit"], "query_preference": 0, "var_weight": 1,
  "weight_select_ratio":20, "repeat_var_weight":1, "depth_penalty":100,
  "eq_unfold": 2, "flatten_goal": 2, "back_demod": 1}`.
* `gj_auto` 1, only when the input has a commutativity axiom (see below):
  three runs with `"demod_unoriented": 1, "ground_join": 1`:
  1. at the limit of the iteration: `{"strategy":["unit"],
     "query_preference": 1, "eq_unfold": 2, "flatten_goal": 0,
     "term_ordering":"lpo", "term_precedence":"freq", "back_demod": 2}`;
  2. at five times the limit: `{"strategy":["unit"], "query_preference": 1,
     "eq_unfold": 2, "flatten_goal": 2, "back_demod": 1}`;
  3. at five times the limit: the run 2 with `"term_ordering":"lpo",
     "term_precedence":"unary_first"`.

With both keys (the default) the second iteration takes up to 16 s more for an
input with a commutativity axiom, and 5 s more for the others. `{"long_auto":0,"gj_auto":0}` gives
the schedule without these runs. The keys `ground_join` and
`demod_unoriented` themselves keep the default 0: only the runs of `gj_auto`
turn them on.

A commutativity axiom is an input clause of one positive equality literal
`f(X,Y)=f(Y,X)`: the same binary symbol `f` on both sides, and two different
variables. The check reads the clauses after clausification, so an axiom in a
`fof` formula or in an included file counts. With `-print 13` or more the
schedule print starts with the line `commutativity axioms: N`, for every
problem.

With `-addkeys` a key of a run is replaced also in these runs:
`-addkeys '{"back_demod":1}'` turns the first run of `gj_auto` into a run with
`back_demod` 1.

### The key `eqw_auto`: runs with the weight keys of an equation in the short iterations of the unit equality schedule

`eqw_auto` (0 or 1; the default 1; 0 turns it off; another value is an error)
is read before the input is parsed, from the guide or with `-addkeys`, like
`long_auto`. It changes only the automatic schedule of unit equality
problems. The iterations of that schedule have the time limits 0.1, 1, 5, 25
and 125 s per run (`max_dseconds` 1, 10, 50, 250, 1250; for a very large input
they start at 5 s). The iterations of 0.1, 1 and 5 s have the six runs
below at their own limit, the iteration of 25 s runs 1 to 3, the iteration of
125 s none. Each run starts with `{"strategy":["unit"], "query_preference": 0, "eq_unfold": 2,
"back_demod": 1`; the rest of the six texts:

1. `"flatten_goal": 2, "term_precedence": "invfreq", "kbo_weights":
   "invfreqrank", "eq_side_weight": 9, "eq_rule_div": 1` (see `eq_side_weight`
   and `eq_rule_div`);
2. `"flatten_goal": 2, "term_precedence": "invfreq", "kbo_weights":
   "invfreqrank", "deriv_depth_weight": 20` (see `deriv_depth_weight`);
3. `"weight_select_ratio": 1000000, "eq_side_weight": 4, "eq_rule_div": 1,
   "deriv_depth_weight": 20`;
4. the text of run 1 with `"eq_side_weight": 1`;
5. `"weight_select_ratio": 1000000, "eq_side_weight": 2, "eq_rule_div": 1`;
6. `"flatten_goal": 2, "term_precedence": "invfreq", "kbo_weights":
   "invfreqrank"`.

The texts are fixed: the keys of `eqpre_auto` and `back_demod_auto` are not
put on them. In runs of 10 s, runs 1 to 3 together proved ten unit equality
problems of CASC-J13 that the schedule without them did not prove in 180 s
on 4 cores: run 1 ARI765-2; run 2 COL003-10, COL042-10, HEN010-10,
LCL195-10, LCL231-10; run 3 GRP662-1, GRP664-10, GRP769-1, GRP770-1. Their
longest proofs took 6 to 7.3 s, so they also go into the 25 s iteration.
Runs 4 to 6 are settings of the same screens with proofs of at most 5 s.
`{"eqw_auto":0}` gives the schedule without these runs.

### The input presaturation: `presat`, `presat_min_clauses`

`presat` (0, 1 or 2; when absent 2; 0 turns it off) and `presat_min_clauses` (a
number from 0 on; when absent 50) are read before the input is parsed, like the keys of the
clausification: from the top level of `-strategytext`, of a strategy file and
of `-addkeys`. Another value is an error of the strategy. `presat` changes the
clause list once, after `cnf_eq_res_del`, `cnf_pure` and `cnf_pred_elim` and
before the analysis of the clauses, so every run of the schedule starts from
the changed list (`wr_presat_clauses` in `Reasoner/cnfsimp.c`). With
`-clausify` the printed clauses are the changed ones, after a line of counts
(`% presat ...`; with `-json` the line is not printed).

* `presat` 1: at most 8 passes over the clauses. A clause with a literal
  `u = u` or with a literal and its complement is removed; a repeated literal
  is removed. A clause with a literal that is an instance of an input unit of
  the same sign is removed (unit subsumption); of two units, one that is an
  instance of the other is removed (of two variants the later one). A literal
  whose complement is an instance of an input unit is removed (unit cut); a
  clause that becomes a unit is a unit of the next pass.
* `presat` 2: as 1, and first, only with equality and without arithmetic, at
  most 4 rounds of rewriting by the input unit equations `l = r` with more
  nodes in `l` than in `r` and no variable more often in `r` than in `l` (at
  most 500 of them). A clause that becomes `u = u` is removed, a literal
  `u != u` is removed, and `cnf_eq_res_del` (when on) is made on the clause.
  A unit equation changed in a round rewrites nothing more in that round, so
  two equations with the same larger side keep that side in one of them.
* A clause of a goal or an assumption (its role) is never removed, only
  shortened; the last literal of a clause is never cut (the empty clause is
  left to the search). A changed clause prints in a proof as a `simplify` step
  from the clause it comes from, with the units of the cuts and the equations
  of the rewriting as the other parents. Its role is the strongest of the role
  of that clause and of the goal and assumption clauses among those units and
  equations: a clause cut or rewritten by a goal unit becomes a goal (a
  negated conjecture), and is never removed afterwards.
* Each step has its own limit of match checks (500000 for the units that are
  instances of other units, 2000000 for the unit subsumption and the unit
  cut, 5000000 for the rewriting) and of rewrite steps (50000); a limit ends
  only its own step. At most 60 units cut one clause (`PS_MAXCUTS`), and a
  rewritten clause of more than 2000 nodes is not kept (`PS_MAXSIZE`).
* Nothing changes with fewer than `presat_min_clauses` clauses, with more
  than 20000 clauses, with more than 5000 clauses and no equality, when every
  clause is a unit equality or a unit disequality, with an attached KB, and
  for a clause with an answer literal.

### The test option `-addkeys`

`gkc -addkeys '{"key":value,...}' ...`: the keys are put into the top level
and into every run of the strategy, also of the automatic schedule, in place
of a key of the same name. The keys of the clausification are read from it
too. It is meant for tests (a method switched on in every run of the
automatic mode) and changes no default.

### `kbo_weights`, `kbo_precedence` and `term_precedence`

The weights and the precedence of KBO, and the precedence of LPO.
`kbo_weights` applies only with `term_ordering` `"kbo"`; with `"lpo"` it is
ignored, since LPO has no weights. Its values:
- `"equal"`: every symbol, constant and variable has the same weight.
- `"invfreqrank"` (E's scheme): the symbols with the most occurrences in the
  input weigh 1, each next smaller number of occurrences one more; a constant
  and a variable weigh 1.
- `"precedence"` (Vampire's `-kws precedence`): a symbol weighs its place in
  the precedence, from 1 for the smallest; a variable weighs 1. A symbol that
  does not occur in the input weighs one more than the greatest place.

`kbo_precedence` and `term_precedence` are one key with two names; it applies
with `"kbo"` and with `"lpo"`. Both names with different values are an error.
Its values (larger is greater):
- `"fields_gint"`: fewer fields is smaller, then the larger `gint` is the
  smaller symbol.
- `"invfreq"` (E): more occurrences is smaller, then the smaller arity, then
  the earlier first occurrence.
- `"invfreqconstmin"` (E): as `invfreq`, but the constants below all other
  symbols.
- `"invfreqconjmax"` (E): the symbols that occur in a clause with the role
  goal or assumption above all others; in each part more occurrences is
  smaller, then the smaller arity, then the earlier first occurrence. The
  roles are those of the list of the run, after `presat` (a clause that
  `presat` changes with a goal unit has the role goal).
- `"unary_first"` (E): the constants smallest, the unary symbols greatest,
  the other symbols between; in each class more occurrences is smaller, then
  the smaller arity, then the earlier first occurrence.
- `"arity"` (Vampire, E): a higher arity is greater; at the same arity more
  occurrences is smaller, then the earlier first occurrence.
- `"freq"` (E): the constants smallest; then more occurrences is greater,
  then the smaller arity, then the earlier first occurrence.
- `"occurrence"` (Vampire's `sp=occurrence`): the symbols in the order of
  their creation, a later symbol greater. No run of the automatic schedule
  uses it.

The occurrences are counted at the start of each run, over all literals of
the clauses of the run (after `presat`, `eq_unfold` and `flatten_goal`),
predicates included. Each symbol has one place for the whole run: a URI
symbol that does not occur in that list is above all symbols that occur, in
the order of its URI number; a symbol created during the search gets its
place the same way. A symbol that is not a URI (a number, a built-in symbol)
weighs as a variable and is below every URI symbol; between two of them
`"fields_gint"` decides. With an attached KB the keys are not used: equal
weights and `"fields_gint"`. Another value is an error of the strategy.

### `kbo_scheme`

A short form of `kbo_weights` and `kbo_precedence`. Its values:
- `"equal"` (the default, also when the key is absent): `kbo_weights`
  `"equal"` with `kbo_precedence` `"fields_gint"`.
- `"invfreq"`: `"invfreqrank"` with `"invfreq"`, the main pair of E.
- `"invfreqconstmin"`, `"invfreqconjmax"`, `"unary_first"`, `"arity"`:
  `"invfreqrank"` with the precedence of the same name.
- `"precedence"`: the weights `"precedence"` with the precedence `"invfreq"`.

When the strategy also has `kbo_weights` or `kbo_precedence`
(`term_precedence`), that key goes before `kbo_scheme` for its part, in any
order of the keys. With `term_ordering` `"lpo"` only the precedence of the
scheme is used (`"equal"` then gives `"fields_gint"`). With an attached KB
the key is not used, as the other two. Another value is an error of the
strategy.

### `sos_ordering` (experimental)

The term ordering with the strategy `query_focus` (set of support). A
missing key keeps the behaviour of gkc until 2026-11: every equation is
stored with both sides as sides that paramodulation starts from, no
demodulator is filed, paramodulation into the given clause has no test of
the ordering, and only paramodulation from the given clause uses the
ordering (before and after the unification). `"full"`: the ordering is used
as in the other strategies (the stored sides, the demodulators and the
rewriting, `demod_unoriented`, and the tests of `para_into_ordered`).
`"none"`: the ordering is used in none of these places. The structural
condition of a variable side (`X` does not occur in the other side) stays.
Another value is an error of the strategy. The key has no effect without
`query_focus`.

### `order_selftest` (test only)

`1`: gkc tests its term ordering (`wr_order_eqterms`, Reasoner/order.c) on
the input clauses and stops before the search. A unit clause `ord(A,B,R)`
states the result `R` for `A` against `B` (1: `A` greater, 2: `B` greater, 3:
neither); `ordw` and `ordk` state a result under `weight_lex` and under KBO
only, and `ordl` under LPO only (under LPO `ord` is not used);
`ordnot3(A,B)` states a result 1 or 2. `term(T)` adds a term and
`ctx(C,H)` a context (the term `C` with the hole variable `H`). Over all
these terms and their subterms the test checks antisymmetry, transitivity,
the subterm property, totality on ground pairs, stability under bindings of
one variable, the agreement of a comparison under bindings with the
comparison of the built instances, and monotony in the contexts. Under KBO
and under LPO it also compares every pair, with and without a binding, with a
second direct implementation of the definition. Under LPO it also checks the
two limits of one comparison on a term of depth 3000 and on a term with 2^40
paths (the line `ORD_LPO_CAP`). The line `ORD_KBO_SCHEME` gives the symbols
in the order of the precedence, with their weights. The lines `ORD_TEST ...` and
`ORD_ORDERING ...` give the counts; see Test/ordering/.

### `test_rewrite_buffer_words` (test only)

`N` > 0: one rewriting (a literal of a derived clause, or the picked clause)
finds its build buffer full after `N` words, so that the tests reach the
handling of a full buffer: the derived clause is dropped, and the picked
clause is kept as it was. The default 0 sets no limit. This key is for tests.

### `ti_selftest` (test only)

`1`: gkc tests its term index (the perfect discrimination tree of
Reasoner/termindex.c) on the input clauses and stops before the search.
Every positive unit equation `l = r` of the input stores `l`; every unit
clause `ti_query(T,E)` asks for the rewrite of `T` by the last stored
equation whose left side matches `T`, and `E` is the expected result (the
constant `none`: no match). For every subterm of the input, the test also
compares the matches of the tree with a plain match against every stored
left side. The last line of the output is `TI_TEST result: queries N
wrong W plain_matches P differences D`. `2`: the same test with the atoms of the unit clauses
as the stored terms (as `unit_cut_match` and `unit_subsume_match` store
them); a clause `ti_query(T,E)` then asks whether a stored atom matches `T`,
with `E` the constant `yes` or `none`. The test files are in
Test/termindex/; `Test/termindex/selftest.sh` runs the test on any input
files. `3`: as `2`, but the tree is compared with a plain unification (not
a match) against every stored atom; `Test/termindex/selftest.sh -m 3` uses
it. `0` or a missing key: no test.

### `unit_propagate` (experimental)

Unit propagation: when gkc keeps a unit clause, it cuts the stored clauses
that have the opposite literal. `1` cuts only clauses of two literals, `2`
clauses of any length; `0` or a missing key means off, the default. The
cut looks for an equal literal (a variant with `unit_variant_hash` at 1),
over the passive clauses and the active copies of the picked clauses.
gkc builds the clause without the literal (a unit resolution, printed as a
resolution step) and makes the longer clause unusable: the pick skips it,
and resolution and paramodulation do not use it as a partner. A shorter
clause that is a unit is propagated in turn. gkc propagates the units kept
since the last pick before it picks the next given clause. Clauses of an
attached KB are not cut and never changed.

### `unit_backsubsume` (experimental)

`1`: when gkc keeps a unit clause, the stored clauses with an equal
literal of the same sign (a variant with `unit_variant_hash` at 1) become
unusable, as for `unit_propagate`. `0` or a missing key means off, the
default. It works with or without `unit_propagate`.

### `queue_weight_limit` (experimental)

Drops a new clause that the coming picks of its queue block would not
reach. `0` or a missing key means off; this is the default.

gkc estimates the budget of picks that remain in the run. With `max_given`
the budget is (`max_given` minus the given clauses so far) times the picks
per given clause so far. With a time limit (`max_seconds`, `max_dseconds`,
`total_seconds` or `total_dseconds`) it is the time left of the limit that
ends first times a pick rate:

* `1`: the picks so far divided by the time since the first pick;
* `2`, `3` and `4`: the picks of the last tenth of the time limit divided
  by the length of that stretch (since the first pick, when the run is
  shorter).

No time budget is made before 5% of the time. With both kinds of limits
the smaller budget counts; with neither there is no limit. Every 32
picks, after the first 10, gkc plays its pick rule (the turns of the four
queue blocks and the ratio of priority-queue picks to first-in picks) on
copies of the queue counters for this budget. For each block this gives a
weight limit (the weight of the first priority-queue clause that the
picks do not reach) and a first-in reach.

At the late weight check of a derived clause, after the present rules,
gkc drops the clause when its weight is above the weight limit of its
block and its position in the first-in list is beyond the reach. The
statistic `stat_queue_limit_dropped` counts these drops. With `3` a unit
clause is never dropped by this limit. With `4` neither a unit clause nor
a two-literal clause is dropped by it (the double cut reads the stored
two-literal clauses), and a clause that it drops still counts in the
mean kept weight that the fill-level rule of `wr_derived_weight_check`
compares with. With `max_given` alone the values
`1` and `2` give the same search, and so do `3` and `4` apart from the
two-literal clauses and the mean weight.

A run with a time limit and this key depends on the CPU time, so two runs
can differ.

### `queue_weight_bound` (experimental)

With `queue_weight_limit` on, `1` drops a derived clause of resolution,
factoring or paramodulation before gkc builds it, when a lower bound of
its weight is already above the limit of its queue block and its
first-in list would not reach it. `0` or a missing key means off; this
is the default. Without `queue_weight_limit` the key has no effect.

The bound sums the weights of the parent literals that stay in the
derived clause (for paramodulation without the literal that the
replacement changes), with every variable at the smaller of
`var_weight` and `repeat_var_weight`, and adds the length and depth
penalties as the clause weight does. A merge of equal literals or a cut
can remove a literal later, so the bound can drop a clause that the late
check would keep. With `queue_weight_limit` 3 or 4 the bound skips
results of at most 1 or 2 literals. The bound is not used with
`use_hornpref`, with `query_preference` 2 or 3, with hyperresolution,
when derived clauses are printed, for results with answer literals, and
when a variable weighs more than a constant. The statistic
`stat_queue_bound_dropped` counts these drops.

The key changes the search. It is experimental and off by default.
## Answer Limit

### `max_answers`

Maximum number of stored answers/proofs requested by the run. This sets
`g->required_answer_nr`. The default in `wr_glb_init_simple()` is `1`; automatic
strategies and examples may set other values.

For answer clauses with `$ans`, this controls how many answers are enough. For
ordinary refutation problems, the first proof is usually enough.

This CLI/strategy parser has one answer limit: `max_answers`. It does not
provide separate distinct-answer and proofs-per-answer strategy keys.

## Strategy Names

The `strategy` value may be a string or an array of strings.

```json
{"strategy": "negative_pref"}
```

```json
{"strategy": ["query_focus", "unit", "posunitpara"]}
```

Accepted names in `Reasoner/guide.c`:

| Name | Effect |
| --- | --- |
| `negative_pref` | Prefer negative literals/clauses in ordering decisions. |
| `positive_pref` | Prefer positive literals/clauses in ordering decisions. |
| `hyper` | Enable hyperresolution behavior and use `hyper_queue`. |
| `unit` | Require one resolution argument to be a unit clause. Sets `res_shortarglen_limit = 1`. |
| `double` | Require one resolution argument to have at most two non-answer literals. |
| `triple` | Require one resolution argument to have at most three non-answer literals. |
| `pure_unit` | Strict unit mode. Sets `res_arglen_limit = 1` and `res_strict_arglen_limit = 1`. |
| `hardness_pref` | Prefer clauses/literals by the hardness heuristics in `strat.c`. |
| `query_focus` | Use goal-oriented set-of-support style queue behavior. |
| `knuthbendix_pref` | Use Knuth-Bendix-style ordering preference for literals/terms. |
| `prohibit_nested_para` | Do not directly nest paramodulation derivations. |
| `prohibit_unordered_para` | Paramodulate only from ordered equalities. |
| `prohibit_deep_para` | Avoid deep paramodulation into terms. |
| `posunitpara` | Paramodulate from positive unit equalities only. |
| `max_ground_weight` | Use maximum ground-literal weight as the base clause weight. |
| `max_weight` | Use maximum literal weight as the base clause weight. |
| `hornpref` | Prefer Horn or closer-to-Horn clauses in selection. |
| `posweightdoublepref` | Enable positive weighted double preference. |
| `negweightdoublepref` | Enable negative weighted double preference. |

Strategy names combine by setting several flags. Some combinations are useful,
for example `query_focus` with `unit`; others may overconstrain search.


### Literal selection for generating inferences

Set the per-run key `literal_selection` in a guide or with `-addkeys`. An explicit guide run uses the established selection rule when this key is absent or set to `"default"`. The following settings select ordinary literals at activation for both given and indexed active premises. Unit clauses need no choice. Hyperresolution, Inst-Gen and attached-KB runs retain their own selection behavior. Answer and interpreted comparison literals keep their special treatment.

| Value | Selection on a non-unit clause |
|---|---|
| `superposition` | All undominated literals under the superposition literal order. |
| `first_negative` | First negative in gkc's sorted clause. Fall back to all maximal literals if none is negative. |
| `smallest_negative`, `largest_negative` | One negative by syntactic symbol count, with the same fallback. |
| `complex` | Prefer a variable-variable disequality, then the smallest ground negative, then the greatest difference in equation-side sizes. For a predicate use the size difference against a single truth constant. |
| `complex_horn` | Use `complex`, allowing a unique strictly maximal positive Horn head to be selected instead. |
| `avoid_positive_predicate` | Prefer a negative whose predicate has no positive occurrence in this clause. Break ties by greatest symbol count. |
| `best_negative` | Compare the best negative to the worst maximal literal. Prefer a negative equality, then greater size, then negative polarity. Choose the qualifying negative or retain all maximal positives. |
| `lookahead` | Choose the negative with the fewest estimated opposite-polarity active resolution candidates, using prefix-bucket lengths. |
| `single_best` | One ordinary literal of either sign: a negative equality first, then the larger symbol count, then the negative sign; the first in the clause on a tie. A positive or non-maximal literal can win, also in an all-positive clause. No fallback to the maximal literals. |
| `unique_max_or_complex` | The maximal literals when the clause has no negative or at most one maximal literal. Otherwise one negative, ranked as E's `SelectMaxLComplexAvoidPosPred`: a maximal negative, then a disequality of two variables, then a ground literal (penalties 100, 10, 1); then the greater `100*abs(l-r)+l+r` of the side weights; then fewer positive literals of the clause with the same predicate (for an equality: the positive equalities). |
| `fewest_inferences` | At activation, the ordinary literal of either sign with the fewest generating inferences with the active clauses: equality resolution, binary resolution and both directions of paramodulation, counted by the inference loops of the run. Ties: not a positive equality, fewer variables at the top level, fewer distinct variables, then the first in the clause. |

The ordered modes compare predicate atoms by gkc's KBO, with a negative above the same positive atom. Predicates rank above proper equations, following iProver's mixed literal order. For an equality compare the multiset of its sides. A disequality contains two copies of each side. Incomparable literals can both be maximal. Ordinary ties in negative selection follow the clause's existing order.

Binary resolution and both directions of paramodulation recheck maximality of ordered literals under the unifier. Heuristically selected negatives bypass this recheck. In `single_best` and `fewest_inferences` the one selected literal of a clause is an explicit choice of either sign, and it stays eligible under the unifier, in both parents and in both directions of paramodulation. In `unique_max_or_complex` a literal admitted as maximal (no negative, or at most one maximal literal) is checked again under the unifier, of either sign; a negative selected by the ranking is not. These modes can miss a refutation; gkc reports no satisfiable result for a first-order search that ends without a proof.

The side weights of `unique_max_or_complex` are E's standard weights: 2 for each symbol occurrence (function symbol, constant, string or number), 1 for each variable occurrence; a predicate atom counts its predicate symbol and is compared with a truth constant of weight 2. The maximal literals come from gkc's literal order above, not from E's ordering, so the set of maximal literals and the case split can differ from E.

`fewest_inferences` runs the inference loops of the given clause once per candidate literal in a counting mode: the same buckets of the active index, the same variable banks, the same orientation tests and partner tests as the actual inferences, and the result functions count a candidate instead of building a clause. Each count stops above the best count so far, so a tie is counted in full. Every literal is counted, also a variant of another literal, since the count depends on the rest of the clause. The count is made before the given clause is filed, so it leaves out inferences of the clause with its own active copy. The choice is stored as the clause's selection mask when the clause becomes active, and the active index keeps it; later active clauses do not change it. In a `query_focus` run the initially active clauses are selected one by one as they are filed, each against the clauses filed before it. A count of a run that has passed its time limit is cut short, as the inference loops stop at that point. The statistics print `stat_sel_fi_choices`, `stat_sel_fi_literals`, `stat_sel_fi_candidates` (candidates examined) and `stat_sel_fi_cutoffs`; a build with `-DGKC_SEL_TIMING` adds the time in microseconds, and a build with `-DGKC_SEL_CHECK` compares each choice with the full counts, the resolution counts with a walk over every bucket of the index, and checks that no binding is left (`stat_sel_check_mismatch`). Factoring uses pairs containing an eligible literal and equality resolution uses eligible disequalities. Existing equation-side, rewriting, inference-budget and time-limit options still apply. The experiment changes literal eligibility and makes no refutational completeness claim for gkc's whole strategy.


## Clause Queue and Role Settings

### `query_preference`

Controls how input roles are mapped to initial clause queues. Internally this
sets `g->cl_pick_queue_strategy`. The default is 0.

| Value | Meaning |
| --- | --- |
| `0` | Single queue for all clauses; no role preference. |
| `1` | Use roles as marked by input: goals, assumptions, and axioms are separated. |
| `2` | Treat non-included axioms and positive conjecture parts as assumptions. Imported/background axioms remain favored. |
| `3` | Only fully negative goal clauses stay in the goal queue; assumptions are treated as axioms. |
| `4` | Put every role into the axiom queue. |

The comment in `glb.h` lists only values 0 to 3, but `clstore.c` implements the
distinct value-4 behavior above.

### `given_queue_ratio`

Set `g->pick_given_queue_ratio`, the ratio controlling selection from priority
queues versus regular queues. The default is 5.

### `weight_select_ratio`

Alias for `given_queue_ratio`.

### `reverse_clauselist`

If nonzero, reverse the initial clause list without the usual sorting. This is
used mainly for non-query experiments and strategy tuning.

## Clause Limits

These limits control which derived clauses are kept. `0` means no limit.

| Key | Field | Meaning |
| --- | --- | --- |
| `max_weight` | `cl_maxkeep_weightlimit` | Maximum kept clause weight. |
| `max_size` | `cl_maxkeep_sizelimit` | Maximum kept clause size. |
| `max_depth` | `cl_maxkeep_depthlimit` | Maximum kept term depth. |
| `max_length` | `cl_maxkeep_lengthlimit` | Maximum kept clause length. |

After strategy parsing, `rmain.c` copies these into the dynamic `cl_keep_*`
limits used by the run.

## Clause Weighting

These keys influence clause and literal weight calculations.

| Key | Default in `wr_glb_init_simple()` | Meaning |
| --- | --- | --- |
| `depth_penalty` | `0` | Penalty for term depth. |
| `length_penalty` | `1` | Penalty for term/clause length. |
| `var_weight` | `5` | Weight for variable occurrences. |
| `repeat_var_weight` | `7` | Additional weight for repeated variables. |

Automatic strategies often override these values aggressively, especially for
large problems.

### `conj_sym_weight`

Default `20`; `0` turns it off, and so does a value from 1 to 10. It is off
with an attached kb (`-usekb`). With a value W above 10, a predicate, function or constant
symbol that occurs in a goal or assumption clause (the answer predicate and
equality left out) weighs `100/W` in `wr_calc_term_weight` in place of 10. With
W=20 such a symbol weighs 5 and every other symbol 10; with 30 it weighs 3; a
value above 100 counts as 100 (weight 1). Variables, equality and the answer
literals keep their weights. Since clause weights only go down, the weight
limits keep their meaning. The weight applies to input and derived clauses, so
it moves clauses across the weight classes of the priority queue. The table of
query symbols is made once per process from the input clauses; the weights of a
run are a table by symbol (`Reasoner/conjweight.c`). The statistics print
`stat_conj_symbols` (the query symbols) and `stat_conj_input_symbols` (the
symbols of the input clauses, equality and the answer predicate left out).

### `eq_side_weight`

Default `1`; a value below 1 counts as 1. With a value M above 1, every
equality atom, positive or negative, in a unit clause or not, weighs

`w(=) + M * max(wl, wr) + min(wl, wr)`

in place of `w(=) + wl + wr`. Here `w(=)` is the weight of the equality
symbol, and `wl` and `wr` are the weights of the left and the right side,
all as `wr_calc_term_weight` computes them (variables, `conj_sym_weight`
and the other weight keys included). The larger side is the side with the
larger weight; the term ordering is not used. The size, the depth and the
other parts of the clause weight do not change. With `1` the weight is
computed as without the key. A larger M makes an equation with one large
side heavier than an equation of the same size with two sides of similar
weight. Since weights only grow, the lower bound of `queue_weight_bound`
stays a lower bound, but an absolute limit such as `max_weight` drops more
clauses, and more clauses reach the largest weight class (10000) of the
priority queue. The weight of an atom is at most 1000000000.

### `deriv_depth_weight`

`deriv_depth_weight` W (a number from 0 to 1000; the default 0, off) adds W
times the derivation depth of a derived clause to the weight with which the
clause enters the pick queues. The derivation depth is 0 for an input clause
and one more than the depth of the deepest parent for a clause made by an
inference (resolution, paramodulation, factoring, unit-resulting resolution
and the others). A simplification keeps the depth of the clause it
simplifies. The depth is at most 255.

Only the pick weight changes. The weight checks of a derived clause (the
limits of the weight and the queue limits) and the mean kept weight use the
weight without the depth term. With W 20, one level of depth costs as much as
about two symbols of the default weight.

The depth is stored in the history of the clause (the bits 16 to 23 of its
priority field) only when W is above 0; with W 0 nothing is stored and the
search is as without the key. With W above 0 the statistics print
`stat_deriv_depth_sum` and `stat_deriv_depth_max`: the sum and the largest
value of the depths of the kept derived clauses.

### `eq_rule_div`

Default `4`; the accepted values are `4`, `2` and `1`, and another value
counts as `4`. It is the divisor of the weight of a positive unit equation
whose larger side, by `wr_order_eqterms`, is not a variable (a rewrite
rule):

* `4`: the sum of the literal weights is halved, and the weight with the
  length and depth penalties is halved again (with `max_weight` or
  `max_ground_weight` in the strategy list only the second halving acts,
  since that weight starts from the largest atom weight);
* `2`: only the halving after the penalties;
* `1`: no halving.

Whether the equation is a rewrite rule does not depend on the key.

## Equality and Rewriting

### `equality`

Set `g->use_equality_strat`. Default is `1`. During run initialization,
`rmain.c` still disables equality if the analyzed input and attached KB contain
no equality clauses.

When enabled and relevant, GKC uses equality reflexivity, paramodulation, and
rewrite/demodulation support.

### `rewrite`

Set `g->use_rewrite_terms_strat`. Default is `1`. Use `0` to disable rewrite
term use while still allowing other equality behavior if `equality` remains on.

Additional equality restrictions are strategy names, not top-level keys:
`posunitpara`, `prohibit_nested_para`, `prohibit_unordered_para`, and
`prohibit_deep_para`.

## SINE

### `sine`

Set `g->sine_strat`. Common values are:

| Value | Meaning |
| --- | --- |
| `0` | No SINE filtering. |
| `1` | Less restrictive SINE filtering. |
| `2` | More restrictive SINE filtering. |
| `3` | Up to n/10 trigger symbols (10 to 10000), tolerance 4, generality 2. |
| `4` | Up to n/15 trigger symbols (10 to 10000), tolerance 2, generality 1. |
| `5` | Up to n/20 trigger symbols (10 to 1000), tolerance 1, generality 1; the schedule uses it (run r214). |

n is the count of input clauses (`Reasoner/analyze.c`). In `-usekb` runs,
`rmain.c` disables SINE for the local strategy run after detecting the shared KB
split.

### `sine_v2` and formula-level selection

All of these keys default to `0`. Set `sine_v2` to `1` for hard
selection or `2` to keep every clause and order its initial age by
selection depth. The selected mode takes precedence over legacy
`sine` in that run. It groups clauses by input formula name and
include status, counting each symbol once per formula. Equality,
variables, numbers and generated Skolem and definition names
are excluded from the trigger relation.

- `sine_tol` is the tolerance in tenths. `0` uses 1.5 and `10` uses 1.0.
- `sine_depth` limits expansion to 1–20 whole breadth-first layers.
  `0` allows expansion until the frontier is empty.
- `sine_g` makes every symbol occurring in at most that many formulas a
  trigger. Other symbols must satisfy the tolerance relative to the
  rarest symbol and the `sine_max_occ` ceiling. A zero ceiling is unlimited.
- `sine_scope` chooses seeds. `0` seeds goals, `1` also seeds
  assumptions and hypotheses, and `2` also seeds all local formulas
  so that only included axioms can be pruned.
- `sine_max_clauses` stops expansion between layers. The final complete
  layer may cross the cap. `0` is unlimited.

Symbol-free formulas stay at depth zero. An input without a relevance
seed is kept in full. Soft mode puts unselected clauses last in the
initial age order and preserves weight order within each depth.

### `pre_sine` (experimental)

Set this top-level key to `1` to select formulas from TPTP input,
including parsed includes, before clausification, with any output mode. It uses goals and
hypotheses, tolerance 1.5 and three expansion layers. This selection
affects the input to all runs in the invocation. The default `0` uses
the full input.

Four keys change the selection of `pre_sine`; they are read before parsing,
as `pre_sine`:

- `pre_sine_tol` (1 to 1000, default 15): the tolerance in tenths; 15 is 1.5.
- `pre_sine_depth` (0 to 20, default 3): the number of expansion layers; 0 means no bound.
- `pre_sine_g` (0 to 1000, default 0): every symbol that occurs in at most
  this many formulas is a trigger for all of them, as `sine_g`.
- `pre_sine_scope` (1 or 2, default 1): `1` seeds the conjectures, negated
  conjectures, hypotheses and assumptions; `2` also seeds every formula of
  the problem file itself (not of an included axiom file).

### The special block: `special_block`

Some keys act on the whole input and are read before parsing, for example
`pre_sine` and `cnf_naming`; a run of the schedule cannot hold them. The
special block runs such keys in helper processes. In a call of at least four
processes (`-parallel 4` or more), the last fork starts the stages of the
block one after the other, after the 1 s block of the schedule. Each stage is
a new gkc process on the same input, with the keys of the stage and one run.
A stage is used only for the problems of its size class. A proof of a stage
prints the line `by special stage N input keys {...}` before the `by run`
line. The stages are in `special_stages` of `Reasoner/makeguide.c`.

- `special_block` (0, 1 or 2; default 1, 0 in the browser build): `0` leaves
  the block out; `2` uses every stage, whatever the size class of the
  problem (for tests). Read before parsing.
- `special_exe` (a file name): the gkc program that the helpers start; by
  default the running program. For tests.
- `helper_fd` and `helper_stage`: set by gkc in the strategy of a helper
  process: the descriptor of the pipe of the print token, which lets only one
  process print its proof, and the number of the stage. Not for use in a strategy.

### `sine_auto`

`sine_auto` defaults to `1`. GKC reads it from the guide or `-addkeys`
before parsing the input. It accepts `0` and `1`. The setting changes
only the automatic schedule of non-unit-equality problems with at least
50 input clauses (without an attached KB, not in LTB mode, not with
`ground_block` 2). With `1`, all baseline runs stay intact and a compact
block of formula-level `sine_v2` runs (`deep5`, `included3`, `hypos2`,
and for equality with 100 or more clauses `hypos3` and `floor16_d3` with
`sine_g` 16) is added to the blocks. Equality runs inherit the schedule's term
ordering (`lpo` with `arity` when `lpo_auto` is `1`, KBO when `0`).
Set `sine_auto` to `0` to leave this block out. Some other runs of the
schedule also have `sine_v2` (rows of `urr_auto` and of the ordinary first-order
block in `Reasoner/schedule/order.tsv`); they stay with `sine_auto` 0. The default for `pre_sine` is `0`.

## Advanced Generation Modes

### `unit_resulting_resolution` and `urr_auto`

`unit_resulting_resolution` defaults to `0`. Set it to `1` for direct
refutations or `2` to generate both units and empty clauses. The run
resolves the literals of an active two- to sixteen-literal clause against
active units using a shared substitution. It can start with either a
newly activated nucleus or a newly activated unit. The smallest indexed
candidate set determines which literal to try next. Only finished
inferences enter the ordinary derived-clause pipeline.

The rule supplements binary resolution and equality inferences. Each
activation has a bound on candidate visits. The rule skips clauses with
answer or special comparison literals and is inactive in legacy
`hyper`, model-guided instantiation, and attached-KB runs.

The opt-in controls for UR runs default to `0`:

- `urr_suppress:1` skips ordinary binary resolution. `2` also skips
  both directions of paramodulation. Factoring, equality resolution with
  reflexivity, and simplification have their own controls.
- `urr_search:1` allows a unit conclusion only at the unique positive or
  unique negative literal of the nucleus. It still searches for empty
  clauses. `2` keeps every survivor eligible and stops after the first
  successful match when the continuation is ground, the shortcut used
  by Vampire's `urr=on` without split conditions.
- `urr_equality:1` with top-level `cnf_eq_axioms:1` adds the existing
  equality axioms to a standalone UR run. The run treats equality
  syntactically and disables native equality inferences, evaluation, and
  demodulation during the run. Congruence combines all arguments of a
  symbol in one nucleus when it fits the UR width limit.
  `urr_equality:2` keeps native equality
  handling and matches either argument orientation in UR. It probes the
  existing prefix index for both orientations.
- `urr_budget` overrides the per-activation candidate limit. `0` uses
  512 visits. Explicit limits from 1 to 65536 are accepted.
- `urr_width` sets the largest nucleus eligible for UR. `0` uses 16.
  Explicit limits from 2 to 256 are accepted.

`urr_auto` defaults to `1` on equality inputs with both unit and non-unit
clauses and no answer literals. Use `-addkeys '{"urr_auto":0}'` to disable
these runs. The first iteration adds three 0.1 s runs: query-focused
pure UR with formula SInE, negative-preference pure UR, and empty-clause-only
UR with ordinary inferences and LPO. The last two first-iteration runs use
formula SInE on inputs of 100 or more clauses. The second iteration adds one
0.8 s run of negative-preference pure UR with formula SInE. The formula SInE
settings are scope 1, depth 3, tolerance 1.5, and generality floor 16. The
other runs keep their settings.

### `instgen`

Instance generation (Inst-Gen without a model), for experiments. When two
complementary literals of the given clause and an active clause unify with a
substitution that binds a variable to a non-variable term, the instances of both
clauses under the substitution become derived clauses (`resolve.c`,
`wr_process_instgen_result` in `derive.c`). An instance is not subsumed by its
parent. Every kept clause is grounded with one constant (`Reasoner/prop.c`).

* `1`: the resolvent of the pair is made as well, and the literals of a pair
  are those that the strategy selects for resolution. After a run without a
  proof the ground set goes to an external solver (`wr_prop_solve_current`);
  that solver is not part of gkc, and the call is skipped when `ground_sat` is
  on.
* `2`: the pairs give the instances only, no resolvent, and every literal of a
  clause takes part in the pairs. Use it with `ground_sat`: the ground set of
  the run, with the instances, goes to PicoSAT in the ground step, and a proof
  prints the instances as `instgen` steps and the refutation as
  `cdclpropres`. With 2 and 3 the instance of a clause is made only when the
  unifier changes the one-constant grounding of its literal (iProver's
  condition): some variable of the literal gets a term that is neither a
  variable nor the constant of the grounder.
* `3`: Inst-Gen guided by the model (Ganzinger and Korovin; iProver's
  `instantiation_loop.ml`), with `ground_sat`. PicoSAT solves the ground set
  during the search, without a decision limit (the end of the slice stops it),
  when the ground clauses passed 2 n + 1 (n: their number at the last solve),
  after 1400 given clauses, and when the queue is empty. A given clause takes
  part in the pairs with one literal only: a literal that is true in the model
  of the last solve (or in the unit values of the grounder), a ground one
  first, then a positive one. After a new model, an active clause whose
  selected literal is no longer true and that has another true literal is given
  again with that literal (its first active copy stays). No factoring, and no
  subsumption of the picked clause and no back subsumption (as iProver:
  `inst_subs_given` and `inst_subs_new` false). A proof by the solver during
  the search counts in `stat_ground_sat_run_proofs`; the statistics print
  `stat_instgen_derived_cl`, `stat_instgen_solves` and
  `stat_instgen_reselected`. Without `cnf_eq_axioms`, equality literals are
  ordinary literals of the pairs and paramodulation runs as usual.
* `4`: as 3, and a pair with a unit clause also gives its resolvent.
* `5`: the combined form, as iProver's instantiation and superposition loops
  that share their clauses. A given clause takes part in resolution with the
  literals that the strategy selects, and in the instances with the literal
  that is true in the model; the active index holds both, and a table keeps
  the two selections of each active clause. A pair gives the resolvent when
  both literals are selected for resolution, and the instances when both are
  the model's literals. Factoring and paramodulation run as usual, also with
  `cnf_eq_axioms`; subsumption of the picked clause and back subsumption stay
  off as with 3. A re-selected clause takes part with its new model literal
  only. Compared with 1, which made the resolvents and the instances from the
  strategy's literals without a model, 5 keeps the resolvents of 1 and takes
  the instances from the model's literals instead.
  With 5 the passive clauses are in two sets of pick queues, as iProver's two
  loops have their own queues: the instances and the input clauses in the
  usual queues, the resolvents, factors and paramodulants in a second set (the
  same kind of queues, each in the weight order of the strategy). The key
  `instgen_ratio` k (default 1) gives k given clauses of the first set for each
  one of the second; when one set is empty the other gives. The statistics
  print `stat_ig5_given_inst` and `stat_ig5_given_res`.

### `cnf_eq_axioms`

`1`: the equality axioms for the runs with `instgen`, as iProver adds them to
its instantiation part: reflexivity, symmetry, transitivity, and for each
function symbol and each predicate symbol of the input clauses the congruence
one argument at a time. A run with `instgen` makes them at its start in its own
buffer and takes them as input clauses; they are not in the clause list of the
database, so a run without `instgen` has the same search as without the key. In
a run with `instgen` 3 or 4 and the axioms, equality is a predicate only: no
paramodulation and no rewriting. With `instgen` 5, paramodulation stays on. A
proof prints an axiom as
`introduced(tautology,[equality_axiom])`. Default 0.

### `propgen`

If nonzero, enable propositional-generation behavior and the follow-up
`wr_prop_solve_current()` call after a run. This path is experimental in this
checkout.

### The ground step with PicoSAT: `ground_sat` and its keys

`ground_sat` N (percent, 0 to 90: a value above 90 is read as 90, a negative one as 0; 0 or absent: off): the grounder of `Reasoner/prop.c`
makes a ground instance of every input clause and every kept clause, and
`Reasoner/groundsat.c` gives the ground clauses to the SAT solver PicoSAT
(`Picosat/`). The ground clauses of the input are checked once per process
before the first run (with `-parallel` each fork checks once); at the end of
a run the search stops at (100-N)% of the slice of the run and the step
checks all ground clauses of the run. When they are unsatisfiable the proof
is the empty clause (`cdclpropres`) from the ground clauses of the clausal
core, each an `instantiation` step from its source clause; a ground clause
prints as its ground atoms. With the key `a = b` and `b = a` are one
propositional variable, a ground `t = t` makes its clause true and a ground
`t != t` is left out. A clause of more than 30 literals is not grounded.

* `ground_sat_min_slice` T (tenths of a second; default 0): no step in a run
  whose slice is shorter than T.
* `instgen_group` 1 (with `instgen` 2 to 5): in one pass of a given clause,
  a partner literal equal (up to the names of the variables) to one met before
  in the pass gives the given clause no second instance; the partner gets its
  instance as before. `stat_instgen_group_skipped` counts the skips. Default 0.
* `instgen_drop_replaced` 1 (with `instgen` 3 to 5): the old record of a clause
  given again with another selected literal is no partner any more (iProver
  takes such a clause out of its active set). `stat_instgen_replaced_skipped`
  counts the partners skipped. Default 0.
* `instgen_runs` k (for tests, default 0): with k > 1 the `instgen` keys (and
  `ground_sat`) hold only in the runs 0, k, 2k, ... of the schedule.
* `instgen_dismatch` 1 (with `instgen` 2 to 5): dismatching constraints, as
  iProver. When the instance of a clause C under a substitution s is made and
  kept (or subsumed), C gets the constraint s: the values of its variables in
  the order of their first occurrence. A later unifier t for C is not used when
  t is an instance of a stored s, found by matching the symbols of the values in
  preorder. An instance dropped by the limits of the strategy stores nothing.
  The constraints are kept by the record of the clause in the active list and
  freed at the start of a run; a clause given again with another selected
  literal (a new record) uses the constraints of its first record. The constraints
  of a clause are indexed: a ground one (no variable in its values) is found by
  a hash of the whole tuple, the others by the first symbol of the value of the
  first variable, and those with a variable there are always tested. `stat_instgen_dismatch_blocked` counts the
  unifiers blocked, `stat_instgen_dismatch_stored` the constraints. Default 0.
* `ground_sat_slice` N (default 0: 2,000,000): a solve with a deadline goes in
  slices of N propagations of PicoSAT. PicoSAT asks the interrupt of the
  deadline only once per 1,024 decisions, which on a set of millions of ground
  clauses can take seconds; after each slice that ends without an answer the
  clock is read, and the solve goes on while time is left. PicoSAT keeps its
  learned clauses and its trace between the calls; the decision limit counts
  over all slices. `stat_ground_sat_slices` counts the calls of the solver.
  Before its search PicoSAT probes failed literals, which reads neither the
  interrupt nor the propagation limit and on millions of variables takes
  seconds (its sort alone 8 s on 8.3 million): with a deadline and more than a
  million variables the solve is plain (no probing).
* The cap `ground_sat_clauses` also stops the walk over the tuples of a
  clause and the grounding of the check of the input clauses: no tuple is
  visited after the cap (before, the walk went on and counted every further
  tuple in `stat_ground_sat_skipped`).
* `ground_sat_max_len` N (default 30): a clause with more than N literals is not
  grounded (with `instgen` the limit does not apply). The instances left out
  for the length are counted in `stat_ground_sat_skipped_len`, apart from the
  cap `ground_sat_clauses` (`stat_ground_sat_skipped`).
* `ground_sat_clauses` N (default 100000): the most ground clauses of one run.
* `ground_sat_decisions` N (default 10000, E's limit): the first decision
  limit of the solver in one step; when a solve ends at the limit and time of
  the share is left, the step solves again with a ten times larger limit,
  until an answer or the end of the share.
* `ground_inst_budget` [q, a, i, c, p]: the most ground instances of one
  clause by its kind, in the order of priority: q a clause of the question,
  a an assumption (also a hypothesis), i another input clause, c a given
  (active) clause, p a kept clause not yet given (passive); 0 is no instance,
  also for a ground clause. The tuples of a clause come in the order of the
  list of constants (all tuples whose largest index is 0, then 1, and so on)
  until the budget of its kind is used. The limits `ground_inst_l`, `_l1`,
  `_l2`, `_lk` stay upper bounds per variable; a limit not given is all
  constants. A given clause is grounded again with the budget of an active
  clause. In the experiment mode the grounding goes by kind: the question,
  the assumptions, the other input clauses, the active, then the passive
  clauses, so a time limit or the cap `ground_sat_clauses` leaves out the low
  kinds. With `ground_stages` the budget is not used, and it replaces
  `ground_inst_cap` and `ground_inst_kind`.
* `ground_sat_input_ms` N (milliseconds; default 0): the check of the input
  clauses before the first run gets N milliseconds of its own, in place of the
  share of the slice of the first run (with 0, as before). With `-parallel`
  only the fork 0 makes the check; the other forks start their runs at once.
  The check grounds every input clause, also one that the loading of the first
  run leaves out (a weight, size or depth over the limits of its strategy).
  The grounding stops at the deadline of the check, as its solves;
  `stat_ground_sat_input_timeouts` counts the checks whose grounding stopped
  there. The check solves without a decision limit (`ground_sat_decisions`
  does not apply), and the deadline stops every solve, also the first. The
  ground clauses go to the solver only before the deadline: when it passes
  while they are given, the check ends without a solve. (Before 30 November
  2026 the first solve of the check had the decision limit, 10,000 by default,
  and the solver could get the ground clauses after the deadline.)
* `ground_sat_input_only` 1: with `ground_sat`, only the check of the input
  clauses: the runs neither ground their clauses nor keep a share of their
  slice for the step, and no run makes the step. Default 0.
  `ground_cc` and `ground_match` act inside the check when they are on.
* `ground_cc` 1: congruence closure on the model of the ground solver (the lazy
  form of DPLL(T) for equality). After a solve that says satisfiable, the true
  equality atoms of the model are closed under congruence over the ground terms
  of the ground set (a variable of a stored atom stands for the constant of its
  grounding). A conflict is a false equality whose sides are in one class, or a
  true and a false atom whose arguments are pairwise in one class. The
  explanation from the proof forest (Nieuwenhuis and Oliveras 2007) gives a
  ground clause ~e1 | ... | ~ek | s = t, or ~e1 | ... | ~ek | ~P(..) | P(..),
  valid in logic with equality; the clauses of all conflicts of one model (at
  most `ground_cc_conflicts`, default 1000) go to the ground set and the solver,
  which solves again, until a refutation, a model without a conflict, or the
  limit of the step (the share of the slice, or the solver's N seconds in the
  experiment mode). A proof prints a conflict clause as
  `introduced(tautology,[congruence])`. The statistics print
  `stat_ground_cc_solves`, `_conflicts`, `_ms` (the closures and the solves of
  the loop), `_closure_ms` (the closures alone), `_len_median` and `_len_max`.
  An explanation skips an equality that the pairs explained so far already
  imply (a union-find of the explained pairs).
  Default 0.
* `ground_cc_check` 1: a test of the closure. After the merges of each closure,
  a naive closure of the same true equalities is computed apart (its own
  union-find; in each round a fresh table of the signatures, until no round
  merges), and the two class counts are compared.
  `stat_ground_cc_checks` prints the closures compared and
  `stat_ground_cc_check_diff` the sum of the differences (0: the same classes).
  The naive closure is slow; the key is for tests. Default 0.
* `ground_match` N (default 0): rounds of instances by matching against the
  ground set after the grounding of round 0, each round followed by a solve,
  within the time limits of the experiment mode, or in the normal step (also
  the check of the input clauses) within the share of the step. 1, 2 and 3:
  a literal of a clause is matched against a ground atom of the last round
  that occurs in the ground set with the other sign (the semi-naive grounding
  of the ASP grounders, in clause form); with 1 one literal is enough and the
  variables left free take the list of constants; with 2 all literals but one
  must match an atom of the set; with 3 all literals (hyper-linking). 4: the
  trigger form of cvc5 without congruence: the minimal terms of a clause that
  contain its variables (an atom other than an equality is a term too) are
  matched against the ground terms of the set; a term with all variables is a
  single trigger, else a set of terms that has them all is a multi-trigger.
  5: the triggers of 4 matched modulo the classes of the congruence closure of
  the last model (needs `ground_cc`; without a complete closure as 4): a
  variable is bound to a class, a compound pattern matches a class through
  each member with its symbol, a later trigger of a multi-trigger with a bound
  variable as an argument starts only at the terms that use a member of that
  class; an instance takes for each class a term of its smallest member. All
  matches of a round are made, not only those with a new term.
  6: as 5, with cvc5's linear rule for multi-triggers: in one matching of a
  clause in a round, a ground term that served at a trigger position in a match
  that made a new instance is not used at that position again (a repeat uses
  no term), and the steps of the join for one clause and round stop at
  `ground_match_steps` (default 100,000). The linear rule can miss an instance
  that needs a term at a position that another new instance of the same round
  used; it is found in a later round only if that other instance then comes as
  a repeat. `stat_ground_match_steps` counts the steps of the joins (values 5
  and 6).
  7: grounding over the reachable atoms, for problems without function
  symbols. A clause is a rule: its negative literals are the conditions, its
  positive literals the conclusions. An atom is reachable when it has a
  positive sign in the ground set. The check starts from the ground input
  clauses only (as `ground_seed_ground_only`). A round matches all negative
  literals of each clause against reachable atoms, one of them against an atom
  whose positive sign is new since the round before; the next literal to match
  is the one with the most bound arguments, and its candidates come from an
  index by predicate, argument place and constant. A variable in no negative
  literal takes every constant of the list, unless such variables have more
  than 2,000 tuples (then the match gives no instance;
  `stat_ground_reach_capped` counts these). A clause without a negative literal
  gets all its tuples in the first round. A negative equation also matches
  c = c for every constant. There is no limit per clause (`ground_inst_cap` is
  not used); the cap `ground_sat_clauses` and the deadline stop the rounds. The
  rounds end when no atom gets a new positive sign, and one solve follows (the
  rounds take at most four fifths of the time left). An instance that is not
  made has a condition whose atom is not reachable, so the set made is
  satisfiable exactly when the full grounding is, provided that the problem
  has no equality, no clause was left out (64 or more variables, or longer than
  `ground_sat_max_len`), no match hit the cap of tuples, and the rounds ended
  on their own. With equality the reachable atoms do not follow the equations
  (p(a) and a = b do not make p(b) reachable), so a model of the set made need
  not be a model of the problem; a refutation is a proof in every case. An instance that a ground
  unit makes true is not added, and a literal that a unit makes false is cut,
  as for every ground clause; such an instance gives no positive sign. With a
  function symbol of arity 1 or more in a clause the value does nothing (the
  ground input clauses are still checked), unless `ground_reach_depth` is
  set. Without a constant the grounder puts its one constant for every
  variable, so the first round makes one instance of every clause.
  `stat_ground_reach_atoms` counts the reachable atoms.
* `ground_reach_depth` N (default 0): `ground_match` 7 on clauses with
  function symbols. With 0 the value does nothing when a clause has a function
  symbol. With N of 1 or more the rounds run, and an atom whose deepest term is
  deeper than N is not reachable (a constant has depth 0, f(t) one more than
  its deepest argument; the atom's depth is that of its deepest argument). An
  instance with such an atom is still made, but its atom does not start
  further matches. A variable in no negative literal takes the constants of the
  list and the ground compound terms of the reachable atoms of depth at most N
  (equal terms once, compared by their structure), within the cap of tuples.
  With the bound the method is not complete; a refutation of the instances made
  is a proof. `stat_ground_reach_deep` counts the atoms deeper than the bound.
* `double_cut_exact` (0 to 3, default 0): a stage mask of the double cut, in
  which a stored two-literal clause `~A | B` removes `A` from a clause
  `A | B | R`. 0: the legacy check. Bit 1 (pick): after the rewriting,
  calculation and unit cuts of a picked clause, its literals as they stand
  are checked (the legacy check looks a rewritten atom up and verifies it
  against the old clause); one cut per pass, with the cutter, the rewrite and
  the unit-cut parents in the history; a picked binary changed at the same
  length is filed in its new form. Bit 2 (derived): the double cut of a
  resolvent confirms the atoms without the literal metadata, which is still
  that of the parents until the clause is kept. 3: both.
* `double_cut_pick_match` (0 to 2, default 0): on a picked clause, after the
  exact cut misses, a stored binary also cuts when one substitution of its
  variables makes its two literals equal to two literals of the clause (one
  of the other sign, one of the same sign): 1 only when the substitution maps
  the cutter's variables one to one onto the variables of those two literals
  (a variant), 2 for any one-way match. The target's variables are not bound.
  The binaries are found in a table keyed by the predicate symbol, the sign
  and the top symbols of the first two arguments of both literals; a
  variable argument of a binary is filed as any symbol. Of several binaries
  that cut, the first filed one is taken. Counters `stat_dc_pick_*` (exact, variant and instance cuts,
  candidates compared, passes), `stat_dc_derived` and
  `stat_dc_filed_rewritten` are printed when one of the two keys is on.
* `ground_trig_noskolem` (0, 1 or 2, default 0; another value is 0): with `ground_match` 4 to 6, a
  term that is or contains a term with a Skolem function is no trigger term. A
  Skolem term of a clause has no ground instance before an instance of the
  clause makes one, so as a trigger it blocks the clause. cvc5 has no such term:
  its nested quantifier stays a literal of the formula. When the other terms
  leave a variable of the clause uncovered, the clause takes its terms as
  before, the Skolem terms with them. Value 2 is the general form: a term that
  is or contains a term with a symbol of which no ground term or atom is in the
  table of the matching now (the closure's with `ground_match` 5 or 6 and
  ready classes) is no trigger term. It is decided in each round, so a symbol
  is allowed again when an instance makes a ground term of it; a Skolem symbol
  falls under it until then. With the seed (no `ground_seed_ground_only`) the
  seed instances give most symbols a ground term.
* `ground_trig_multi` (0 or 1, default 0): with `ground_match` 4 to 6, a clause
  that has single triggers (terms with all its variables) also takes the
  multi-trigger of its other terms, as cvc5's `--multi-trigger-when-single`.
  The two triggers share the budget of the clause in a round.
* `ground_trig_order` (0 or 1, default 0): with `ground_match` 4 to 6, the
  terms of a multi-trigger are taken by the most new variables first (the
  first of equals), until they cover the variables of the clause. Without the
  key they are taken in the order of the literals while they add a variable.
  cvc5 orders its candidate terms by a weight and then by the order of the
  formula; the literals of a gkc clause come in another order than the parts of
  the formula, so a rule that does not depend on the order is used.
* `ground_match_new_only` (0 or 1, default 0): with `ground_match` 1 to 6,
  the budget of a clause in a round (`ground_inst_cap`, or
  `ground_inst_budget` by kind) counts only the instances added to the ground
  set. An instance that repeats one made before, is true by an atom already
  true, or is a tautology is not counted. The instances tried for a clause in
  a round have their own bound: `ground_match_steps` when it is set, else 16
  times the budget. Without the key every instance tried counts, so a clause
  whose first matches were made in an earlier round can spend its budget on
  them again in each later round.
* `ground_check_reverse` (0 or 1, default 0): the order of the check of the
  input clauses. With 1 the check reads the clause list from its end: the
  instances of the start of the check and the source clauses of the matching
  (within each kind) come in the reverse order. The check depends on its start
  state, and the reverse order proves other problems than the list order; the
  block of `ground_block` has a run with it for FEQ.
* `ground_sat_phase` (0 to 3, default: PicoSAT's own): the default phase of
  PicoSAT for the ground step (`picosat_set_global_default_phase`): 0 false,
  1 true, 2 Jeroslow-Wang (PicoSAT's default), 3 random. A test key for the
  start state of the solver.
* `ground_trig_free` (0 or 1, default 0): with `ground_match` 4 to 6, a
  clause with a variable that is in no compound term (no atom other than an
  equation and no subterm covers it, as in `X = a | X = b`) gets no trigger and
  no instance from the matching, as in cvc5. With the key the terms found are
  the trigger, and the variables they leave free take the constants of the
  list in stages, within the budget of the clause in a round; with no term at
  all the clause gets those instances alone.
* `ground_seed_ground_only` (0 or 1, default 0): the check of the input
  clauses grounds only the ground input clauses; a clause with variables gets
  its instances from the matching (`ground_match`). The same holds for every
  grounding of a clause by the list of constants: at the loading of the
  search (without `ground_sat_input_only`), in the stages and in the steps of
  the search.
* `ground_eq_res` (0 or 1, default 0): the check of the input clauses reads
  copies of the input clauses after equality resolution with deletion (the
  pass of `cnf_eq_res_del` on each clause, on copies): its grounding of the
  input clauses and the source list of the matching use the copies. The
  search keeps its clauses. Each copy has the history of its steps from the
  original, so a proof cites the step. With `cnf_eq_res_del` on for the
  problem the key does nothing. `stat_ground_eq_res_lits` counts the literals
  removed in the copies. The copies are made inside the time of the check
  (`ground_sat_input_ms`). `cnf_eq_res_del` is 1 by default, so the
  `ground_eq_res` 1 of the runs of the ground block changes nothing in a
  default call; it acts with `-addkeys '{"cnf_eq_res_del":0}'`.

  On `ground_seed_ground_only` and `ground_match`: without
  `ground_seed_ground_only` the seed holds one instance of every input clause,
  and the terms of these instances are candidates of the triggers. cvc5's
  candidates are only the terms of the asserted literals. With `ground_match`
  6 a seed term can take a term that the needed instance uses under the linear
  rule (Test/match/m14). The instances of one clause in one round stop at the
  budget of its kind (`ground_inst_budget`, else `ground_inst_cap`). The
  statistics print `stat_ground_match_rounds`, `_made` and `_matches`.
* `ground_sat_exp` 1: an experiment mode, for the search of useful settings
  under looser limits; not for the final schedule. The search of a run gets its
  whole slice of N seconds and no ground clause is made during it; after a slice
  without a proof the grounding runs for at most N seconds (the input clauses,
  the given clauses as active ones, the kept clauses as passive ones, with the
  options that are set), then the solver for at most N seconds (the decision
  limit ten times larger after each solve that ends at it). With `ground_stages`
  the stages alternate with the solves, each from the rest of its N seconds. A
  run takes up to 3 N seconds. The statistics print the time of the grounding
  and of the solver and whether each ended at its limit.

Without the keys below every variable of a clause gets one constant: the
constant with the most occurrences in the input (else the integer 1). With
`ground_inst_l`, `ground_inst_l1`, `ground_inst_l2` or `ground_inst_lk`
above 1 a clause gets several ground instances, from an ordered list of the
constants of the input. A constant here is a symbol without arguments at an
argument place, a Skolem constant of the clausification included.

* `ground_inst_l` L (default 1): a clause with one variable gets the first L
  constants of the list.
* `ground_inst_l1` L1 and `ground_inst_l2` L2 (default 1): a clause with two
  variables: the variable in more literals of the clause (on a tie the one
  with the smaller number) gets the first L1 constants, the other the first
  L2.
* `ground_inst_lk` K (default 1): a clause with three and more variables:
  each variable gets the first K constants.
* `ground_inst_cap` N (default 64): the most instances of one clause. The
  instances come by stages of the largest index s of the tuple. Inside a stage
  the tuples are made directly: for each position p that can take s (the first
  position with the index s), the positions before p take 0..s-1 and the
  positions after p take 0..s, the last variable fastest. For two variables:
  (0,0); then (1,0), (1,1), (0,1); then (2,0), (2,1), (2,2), (0,2), (1,2); and
  so on. (Before 30 November 2026 the walk visited all tuples up to s and kept
  those with the largest index s, in the order (0,1), (1,0), (1,1) for stage 1;
  a cap that cuts a stage now keeps other tuples than before.)
* `ground_inst_kind` 1, 2 or 3 (0: off; another value is read as 1): the limits above by the kind of a clause (the
  shares `GROUND_KIND_SHARES` in `Reasoner/prop.h`). 1: an input clause of the
  question or of an assumption gets them in full, another input clause and a
  given (active) clause half of them (at least 1), a kept clause that is not yet
  given (passive) one instance. 2: all in full, a passive clause no instance.
  3: as 1, but a passive clause no instance. A given clause is grounded again
  when it becomes active, so with 2 and 3 a kept clause is grounded only when it
  is given. 2 and 3 work with one instance per clause as well.
* `ground_stages` 1: the instances by stages of the largest index instead of
  the limits above: a new clause gets one instance (the first constant for
  every variable); the ground step then adds stage after stage (all tuples of
  all clauses whose largest index is the stage), each followed by a solve,
  until a proof, the cap `ground_sat_clauses` or the end of the list.
* `ground_split` 1 (with several instances on): a clause of three to 20
  variables is split before grounding (non-ground splitting, Tammet 2003): over
  the smallest set V of variables (up to 3) such that its literals fall into two
  parts C1, C2 whose other variables are disjoint, into `C1 | $gsK(V)` and
  `~$gsK(V) | C2`, each with fewer variables; C1 is the part with the fewest
  variables; the split is repeated on the new clauses. The pieces are grounded
  in place of the clause. In a TPTP proof `$gsK` has the definition
  `$gsK(V) <=> ![W]: C2` (W: the other variables of C2), printed as an introduced
  definition (role definition, with new_symbols); the
  clause `~$gsK(V) | C2` follows from it, and `C1 | $gsK(V)` (`split`) from the
  clause and it. The statistics print `stat_ground_splits`, and
  `stat_ground_max_vars` the most variables of a clause grounded with several
  instances (with the split, of a piece).
* `ground_const_pos` 1 (with several instances on): the constants of a variable
  restricted by its argument places (the structural constraints of Schulz, FLAIRS
  2002). A variable at argument i of a predicate P in a literal of one sign gets
  only the constants that stand at argument i of P in the input literals of the
  other sign; a variable or a compound term there removes the restriction of the
  place; a variable at several places gets the intersection, in the order of the
  list. A predicate of the input without literals of the other sign gives no
  constant (every instance has a pure literal); a predicate not in the input
  (`$gsK`) and the equality predicate restrict nothing; a variable inside a
  function term is not restricted. A variable left without a constant gets the
  first constant of the list. The table of the places comes from the input
  clauses only: a derived clause can have a constant at a place where the input
  has none, and the filter then leaves out an instance that would meet it.
  Every instance stays a consequence, so no wrong proof comes from it, but the
  key can lose proofs. The statistics print `stat_ground_pos_restricted`.
* `ground_pure` 1: before each solve, the repeated pure-literal filter on the
  ground clauses of the run: a clause with a literal whose propositional
  variable occurs with one sign only among the clauses left is left out,
  repeated until none is left out. The filter is a work list over the
  occurrence lists of the variables (a clause is looked at again only when a
  count of one of its variables drops to 0), and the clauses left are sorted
  by length in one counting pass; in the check of the input clauses with its
  own time the deadline stops it. (Before 30 November 2026 it made full passes
  over all clauses until a pass removed nothing, without a deadline: on a
  chain of implications with 3 million ground clauses it ran past the limit.) The solver is then made again from the
  clauses left, the unit clauses first and the others by length (as E's
  eground). It works with one instance per clause as well. The statistics print
  `stat_ground_pure_removed` (the clauses left out at the last solve).
* The list of constants takes the constants that occur as an argument of a
  predicate or a function in the input clauses; a propositional atom (a
  predicate without arguments) is not a constant of the list. (Before 30
  November 2026 a propositional atom took a place in the list, so within a
  limit L a clause could get it in place of a constant.)
* `ground_const_order`: the order of the list. `"freq_question_assumption"`
  (the default): the constant with the most occurrences, then the constants
  of the question (the clauses of the role goal), then of the assumptions
  (the roles hypothesis and assumption), each part by the number of
  occurrences. `"freq_question_assumption_rest"`: the same, then the other
  constants by the number of occurrences. `"rarest_conjecture"` (the rule of
  E): the constants of the question, the rarest first, then the others by
  the number of occurrences.

A ground clause made before (for example the first tuple of a given clause,
grounded again as an active clause) is dropped and not counted. The
statistics print `stat_ground_inst_qa`, `_input`, `_active`, `_passive` (the
ground clauses made by the kind of their clause) and
`stat_ground_sat_repeated`.

In a proof an instance with several variables shows its substitution as
`$subst(c1,...,ck)` in the order of the variable numbers, in TPTP as
`ground_with(c1,...,ck)`.

### Numeric instantiation

Numeric instantiation is a bounded arithmetic aid. It generates
only bounded numeric instances of a clause with recognized non-ground
arithmetic, then relies on the existing ground calculator and ordinary clause
processing. It is not SMT solving or general algebraic reasoning. Conservative
mode 1 is enabled by default; set the key to `0` to disable it explicitly.

| Key | Default | Meaning |
| --- | --- | --- |
| `arith_instantiation` | `1` | `0` disables it; `1` uses conservative one-variable search; `2` permits a bounded two-variable and deeper search. |
| `arith_inst_max_vars` | mode-dependent | Maximum variables in one candidate substitution (`1` or `2`). |
| `arith_inst_candidate_limit` | `4` / `6` | Local numeric candidates considered per arithmetic clause. |
| `arith_inst_probe_limit` | `16` / `32` | Candidate probes per clause. |
| `arith_inst_keep_limit` | `2` / `4` | Useful generated instances retained per clause. |
| `arith_inst_depth_limit` | `1` / `2` | Maximum numeric-instantiation ancestry depth. |
| `arith_inst_global_limit` | `1000` | Candidate probes allowed in one run. |

The key `arith` (`auto`, `on`, `off`; also the option `-arith`) is read only
at the top level, before the input is parsed; in the section of a run it has
no effect. A key `arith` in a strategy overrides the option `-arith`, since it
is read later. It acts on all runs: `off` sets mode 0, `on` at least mode 1 and also probes literals
`number = term`; `auto` probes these literals when the input has a number and
equality. With a number and arithmetic or equality in the input (`auto`), or
always (`on`), the automatic schedule uses mode 2 in more runs: the first two
runs of each block again, right after them, and every third run of the block
from the fifth on (`Doc/AUTOMATIC_SCHEDULE.md`).

The paired values are for modes `1` and `2`. Explicit limits override those
mode defaults and are clamped to safe ranges. The feature is inert unless
computation functions are enabled and either the input contains a recognized
non-ground arithmetic operation, comparison, conversion, rounding operation,
unary minus, or numeric type test, or the probing of `number = term` literals
of the key `arith` applies (a number and equality in the input, or `on`). It targets arithmetic arguments and comparison boundaries
sparingly; a generated instance is retained only when ground calculation gives
immediate syntactic progress. The original clause remains available.

For example, select the stronger mode with:

```json
{
  "strategy": ["unit"],
  "query_preference": 0,
  "arith_instantiation": 2
}
```

Use the ordinary JSON strategy mechanisms described above for portfolios and
per-run overrides. With statistics enabled, an enabled run prints `arithinst:`
counter lines for scanned clauses, probes, retained instances, proofs, and
rejections. See `Doc/ARITHMETIC_INSTANTIATION.md` and the arithmetic examples for
scope and limits.

## Output Keys

### `print`

`1` enables normal printing. `0` forces `print_level` to no-print behavior in
`rmain.c`.

### `print_level`

Detail level. The same level bands are used by the command-line `-print` flag.

In the `gkc` CLI, the nonzero database-header print level (default `10`, or the
value supplied with `-print`) is reapplied after each run object is parsed. It
therefore overrides this strategy key in normal use. With `-print 0`, the
header value is not reapplied and a strategy `print_level` can take effect:

| Level | Effect |
| --- | --- |
| `0` | Suppress almost all printing. |
| `1` to `10` | Tiny/default proof output. |
| `11` | Extra proof/history detail. |
| `12` | Run starts and strategy text. |
| `13` to `15` | Low-detail run/statistics output. |
| `16` to `20` | Include final given clauses. |
| `21` to `30` | Include initial/final given clauses and derived clauses. |
| `31` to `50` | Detailed parser, active/passive, derived, and selection diagnostics. |
| `51+` | Detailed diagnostics plus internal data structure dumps. |

### `print_json`

If nonzero, request JSON output and JSON clause printing.

### `print_tptp`

If nonzero, request TPTP/CASC-style output and proof printing. `1` also turns
arithmetic computation off (`use_comp_arithmetic` 0), and with it numeric
instantiation; the option `-tptp` keeps arithmetic computation on. If set to
`0`, `guide.c` also disables FOF source/skolem proof storage flags and leaves
arithmetic computation enabled.

Do not request both JSON and TPTP output in the same run.

## Multiple Runs

The `runs` key is an array of run objects. `wg_run_reasoner()` tries the run
sections in order. In parallel mode, different worker processes may take
different subsequences of the run list, so the first proof found and trace order
can vary.

Use `-parallel 0` when comparing strategy behavior.

```json
{
  "print_level": 15,
  "runs": [
    {"max_seconds": 1, "strategy": ["unit"], "query_preference": 0},
    {"max_seconds": 1, "strategy": ["negative_pref"], "query_preference": 0},
    {"max_seconds": 5, "strategy": ["hardness_pref", "posunitpara"], "query_preference": 1}
  ]
}
```

## Query Roles

Roles come from the parser and affect search primarily through queue placement
when `query_focus` and nonzero `query_preference` are used.

In JSON/JSON-LD-LOGIC input, `@question` expands to a question role and answer
collection machinery. In TPTP-style input, roles such as `axiom`, `assumption`,
`conjecture`, and `negated_conjecture` influence the same role counters and
queues.

Operationally:

* goal/question clauses are useful with `query_focus`;
* assumptions can receive different initial queue treatment;
* imported/background axioms may be treated differently from local axioms under
  `query_preference: 2`.

See `Doc/ARCHITECTURE.md` for the active/passive initialization sequence.

## Practical Examples

Small deterministic proof run:

```json
{
  "print_level": 10,
  "max_seconds": 10,
  "strategy": ["negative_pref"],
  "query_preference": 0
}
```

Query-answering run:

```json
{
  "print_level": 15,
  "max_seconds": 30,
  "strategy": ["query_focus"],
  "query_preference": 1,
  "max_answers": 3
}
```

Equational run with restricted paramodulation:

```json
{
  "print_level": 15,
  "max_seconds": 20,
  "strategy": ["hardness_pref", "knuthbendix_pref", "posunitpara"],
  "query_preference": 0,
  "equality": 1,
  "rewrite": 1
}
```

Single-threaded debugging run:

```json
{
  "print_level": 30,
  "max_seconds": 5,
  "strategy": ["negative_pref"],
  "query_preference": 0,
  "reverse_clauselist": 0
}
```

Run it with:

```sh
./gkc problem.txt -parallel 0 -strategy debug_strategy.json
```

## Accepted Top-Level Keys

Every key that `Reasoner/guide.c` reads has a heading in this file: the keys of
a run (`wr_parse_guide_section`) and the keys read before the input is parsed
(the table `wr_preparse_keys`: the `cnf_*` and `presat` keys, `pre_sine*`, the
`*_auto` schedule keys, `special_block`, `strategies`, `arith`). A key that
gkc does not know gives a warning. The key `max_forks` is not read (its code
is commented out), so it gives this warning too.

The accepted strategy names are listed in the Strategy Names section above.
