# AVATAR and Clause Splitting

gkc has two ways to split a clause whose literals fall into parts that share no
variable: AVATAR (key `avatar`), which uses a SAT solver to choose the parts,
and splitting by new predicates (key `clause_split`), which uses no solver. Both
are off by default. The keys and their values are in
`Doc/strategy_reference.md` under `avatar` and `clause_split`.

## 1. AVATAR

The method follows AVATAR of Vampire (Voronkov, 2014).

* **Components.** A picked clause is split into components: groups of
  literals that share no variable with the other groups. A component `C` gets
  a propositional name `gkc_avatar_K`, defined as `gkc_avatar_K <=> ! [X] : C`.
  A component equal to an earlier one up to the names of its variables gets
  the earlier name.
* **The SAT side.** The split clause becomes the propositional clause
  `n1 | ... | nk | ~s1 | ... | ~sm` of the names of its components and the
  negated names of its own support `s1 ... sm`. PicoSAT (incremental) holds
  these clauses. Its model makes at least one literal of each such clause
  true.
* **The first-order side.** When a name becomes true in the model, its
  component goes into the search as a clause with that name as its
  assumption. For a ground component, a false name puts the negated literal
  into the search. With `avatar_min_model`, a name whose value the model
  changes gives no clause when no SAT clause needs it.
  Each derived clause has a support: the set of names it depends on (the
  union of the supports of its parents).
* **Conflicts.** An empty clause with a non-empty support is a conflict: the
  negation of its support becomes a SAT clause, and the solver gives a new
  model. Clauses whose support is no longer true in the model are retired.
  Clauses without a support stay across model changes.
* **The end.** An empty clause with an empty support, or an unsatisfiable SAT
  side, is a proof.
* **Simplification.** A clause may simplify another clause only when its
  support is a subset of the other's. The keys `avatar_cond_reduce`,
  `avatar_kept_reduce`, `avatar_simp` and `avatar_min_model` change these rules
  and the model.

An AVATAR run uses resolution, factoring, paramodulation, subsumption,
demodulation and the basic unit cuts. Some other simplifications are off in it
(the reference lists them; `avatar_simp` turns some on again).

### The code

| File | Contents |
| --- | --- |
| `Reasoner/avatar.c` | the components and their names, the supports, the SAT calls, the model updates, the retiring of clauses, the statistics |
| `Reasoner/avatarproof.c` | the propositional part of the proof: the solver's refutation is replayed as reverse unit propagation (RUP) steps, with a work limit |
| `Reasoner/satsolver.c` | the calls of PicoSAT |

### When AVATAR is on

The key `avatar` 1 takes effect only when the run has `-tptp`, stores the
history, and has no `-json`, no shared knowledge base, no answer clauses, and a
strategy that is a JSON object (`Reasoner/rmain.c`). Otherwise the run is an
ordinary run. So a call without `-tptp` gives an ordinary proof, without the
names.

An AVATAR run switches off the methods that do not keep the support of a
clause (`wr_avatar_methods_off()` in `Reasoner/rmain.c`): the ground step and
the check runs, ground joinability, propagation, Inst-Gen, arithmetic
instantiation, unit propagation, the strong cut, the double cut keys,
`demod_unoriented`, `demod_source` and hyperresolution. With `avatar_simp`
bit 1 the matched unit cut and unit subsumption stay, under the test of the
support; with bit 4 unit resulting resolution stays, with the joined support
of its parents.

### The data

`g->avatar_state` (`struct wr_avatar_state` in `Reasoner/avatar.c`) holds:

* `sat`: the PicoSAT solver, with the trace for the proof;
* `vars`: the components (`avatar_component`), one per propositional
  variable: the canonical key of the component, its name `gkc_avatar_K`, its
  definition and its two clauses, the value in the current model and the
  epoch since which it has that value;
* `history`: an open-addressing table from the history record of a clause to
  its AVATAR data (`avatar_history`): the support, the kind of the node, the
  epoch of its birth, and the flags `active` and `picked`;
* the supports (`avatar_set`): sorted arrays of signed variable numbers,
  interned in `sets` by their hash, so that equal supports are one object;
* `rows`: the SAT clauses as rows for the replay of the proof;
* `context`: the support of the inference being made, the union of the
  supports of its parents (`wr_avatar_context()`, `wr_avatar_context_n()`).

The tables of the state come from `sys_realloc` through `room()`, which
counts the bytes against `AV_MAX_BYTES`. The solver counts its own memory
(`wr_sat_bytes()`) with the same limit. The state record and some temporary
arrays come from `sys_malloc` and are not counted. The state is made by `wr_avatar_init()` at the start of a run and freed
by `wr_avatar_free()` at its end.

**The canonical key.** A component equal to an earlier one up to the names of
its variables gets the earlier name. Its key is made for each numbering of its
variables: the literals are encoded with that numbering, sorted, and repeated
literals dropped. The key is the smallest of these encodings. At most
`AV_MAX_PERMUTATIONS` (4096) numberings are tried, a component has at most
`AV_MAX_VARS` (8) variables, and a key has at most `AV_MAX_WORDS` (2048)
words; a clause with a larger component is not split.

### The functions and their place in the loop

| Function | Called | What it does |
| --- | --- | --- |
| `wr_avatar_pending()`, `wr_avatar_update()` | top of the loop | after a split or a conflict, solves the SAT side; a new model activates the components that became true (`activate()`) |
| `wr_avatar_pick()` | after the pick | skips a clause picked before or whose support is not true in the model |
| `wr_avatar_context()` | before the forward subsumption, and in each inference | sets the support of the clause or of the new clause |
| `wr_avatar_split()` | after the forward subsumption | splits the picked clause into components; the clause goes to the SAT side |
| `wr_avatar_split_kept()` | the shared final steps of a derived clause | with `avatar_split_keep`, splits a kept clause |
| `wr_avatar_conflict()`, `wr_avatar_conflicted()` | `wr_register_answer()` (`Reasoner/history.c`) for an empty clause, and the loop after each proof check | an empty clause with a support goes to the SAT side as the negation of its support; the loop goes on |
| `wr_avatar_reducer()`, `wr_avatar_subsumes()`, `wr_avatar_rewriter()` | the cut, subsumption and rewrite lookups | a clause reduces another only when its support is a subset of the other's (`avatar_cond_reduce` and `avatar_kept_reduce` relax this) |
| `wr_avatar_dead()` | through `WR_BD_DEAD()` | a clause whose support is no longer true is skipped |

`Doc/SEARCH_AND_DERIVATION_PIPELINE.md` (Step 2.8) shows these places in the
order of the loop.

### Limits

| Limit | Value | When it is reached |
| --- | --- | --- |
| literals of a split clause (`AV_MAX_LITS`) | 64 | the clause is not split |
| propositional variables (`AV_MAX_VARIABLES`) | 65536 | no further split |
| SAT clauses (`AV_MAX_ROWS`) | 1000000 | no further split |
| clauses with AVATAR data (`AV_MAX_CLAUSES`) | 4000000 | the state fails |
| memory of the state (`AV_MAX_BYTES`) | 256 MB | the state fails |
| model changes of a run (`AV_MAX_SWITCHES`) | 100000 | the state fails |
| work of the proof replay (`RUP_WORK_LIMIT`, `Reasoner/avatarproof.c`) | 50 million steps | the proof is not made |

A failed state ends the run with the return code of a time limit. The solves
and the replay stop at the deadline of the run.

### The proof

An AVATAR proof needs `-tptp`. It has the definitions of the components, the
first-order steps with the names as literals, and the propositional steps. The
proof below comes from the regress case `avatar_conditional`:

```
./gkc -tptp -parallel 0 -seconds 3 -strategy Test/avatar/guide.json -addkeys '{"presat":0}' Test/avatar/conditional.p
```

Without `presat` 0 the input simplification finds a shorter proof without
AVATAR steps.

```
fof('1',definition,(gkc_avatar_1 <=> (! [X1] : (t(X1)))),introduced(definition,[new_symbols(naming,['gkc_avatar_1'])])).
cnf('2',plain,(~gkc_avatar_1 | t(X)),inference(avatar_component,[status(thm)],['1'])).
cnf('3', axiom, (~t(b)),
  file('Test/avatar/conditional.p','e')).
cnf('4', plain, (~gkc_avatar_1),
  inference(resolution,[status(thm)],['2','3'])).
...
cnf('11',plain,(gkc_avatar_1 | gkc_avatar_2),inference(avatar_split,[status(thm)],['9','1','10'])).
cnf('12',plain,(gkc_avatar_2),inference(resolution,[status(thm)],['4','11'])).
...
cnf('16',plain,($false),inference(resolution,[status(thm)],['12','15'])).
```

* `avatar_component`: the clause `~name | C` of a component from its
  definition.
* `avatar_split`: the clause of the names from the split clause and the
  definitions of its components.
* The propositional refutation prints as resolution steps between clauses of
  names. When the SAT side is unsatisfiable, `wr_sat_write_rup()` writes the
  refutation of PicoSAT as reverse unit propagation (RUP) steps into a
  temporary file, and `wr_rup_replay()` (`Reasoner/avatarproof.c`) turns each
  step into resolution steps over the stored SAT clauses.

### In the automatic schedule

`Reasoner/schedule/runs.tsv` has 6 runs with `avatar` 1 (r225, r226, r274,
r310, r311, r312). All six have `avatar_kept_reduce` 1, `avatar_simp` 7,
`avatar_min_model` 1 and `avatar_cond_reduce` 0; r226 and r312 also have
`avatar_split_keep` 1. r311 and r312 add unit-resulting resolution, and r310
to r312 add `sine_v2`. `Reasoner/schedule/order.tsv` puts them into 45 places
of the blocks: r225 and r226 for FEQ and FNE inputs under 500 clauses, r274
for FEQ inputs of 50 to 999 clauses, r310 to r312 for FEQ inputs of 100 to
999 clauses. No schedule key turns them off, but the key `strategies` cuts
some rows: of the 45 rows, 25 are `strong` (r226, r310, r311), 14 `default`
(r225 everywhere, some rows of r226, r274 and r312) and 6 `all`, so
`-strategies strong` keeps only rows of r226, r310 and r311. `Reasoner/schedule/arith.py` also made 4
`numarith` copies of these rows (r310, r311, r312 in FEQ 100-999, r226 in FNE
under 10 clauses): an AVATAR run sets `arith_instantiation` to 0, so such a
copy repeats the search of its row when the fact `numarith` holds.

**What AVATAR gives.** With its option keys, AVATAR proved 6 problems that
the 4-core 180 s runs of the schedule of that time did not prove: GEO310+1 and
GEO330+1 of CASC-J13, and GEO311+1, GEO317+1, ITP021+1 and SYO606+1 of
CASC-30. The key `avatar` alone, or without `avatar_kept_reduce`,
`avatar_min_model`, unit-resulting resolution or the unit cut by matching,
did not prove GEO310+1. Added to every run of the default schedule, the AVATAR
keys gave 1 proof on the 101 CASC-J13 FOF problems that the schedule missed;
so AVATAR stands in a few runs only.

## 2. Splitting by new predicates (`clause_split`)

A clause with two or more parts that share no variable, at least two of them
not ground, is replaced by:

* the clause `~n1 | ... | ~nk | G` of the names of the parts and the ground
  literals `G`;
* for a part `L` named for the first time, the definition clause `n | L`.

At print level 16 and more, `clause_split` prints one line per split:
`% csplit len L parts P ground G new N depth D` (`Reasoner/avatar.c`).

A name is a propositional symbol `gkc_split_K`, defined as
`n <=> ~(! [X] : L)`. A part equal to an earlier part up to the names of its
variables gets the earlier name. The value of the key chooses the clauses that
are split: 1 the input clauses, 2 also the kept derived clauses, 3 the input
clauses and each picked clause. With `clause_split_ground` 1 a clause with
one part that is not ground and at least one ground literal also splits. The
proof prints the definitions and the steps `split_definition` and
`split_clause`. The schedule has no run with this key.

The code is in `Reasoner/avatar.c` (`wr_csplit_init()`, `wr_csplit_store()`).
It uses the state of AVATAR for its names and their canonical keys, with a
table of the symbols of the names (`csnames`). The state has a PicoSAT
solver, but `clause_split` does not use it. The conditions are those of
AVATAR: `-tptp`, the history, no `-json`, no shared knowledge base, no answer
clauses, a strategy that is a JSON object; and `avatar` must be off. The trace
of the search (print level 20) prints the names as propositional atoms
`$pr(gkc_split_K)`. The statistics
line `% clause_split` gives the splits and the reused names.

## 3. Tests

`Test/avatar/` (AVATAR; `check_proof.py` checks the form of a proof) and
`Test/csplit/` (`clause_split`). The cases are rows of
`Test/regress_cases.tsv`.
