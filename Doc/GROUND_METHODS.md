# Ground and Propositional Methods

gkc has several methods that replace the variables of clauses by ground terms
and give the ground clauses to a SAT solver. This document explains what each
method does, where its code is, how it prints in a proof, and where its tests
are. The keys and their values are in `Doc/strategy_reference.md`
(`ground_sat` and the keys after it, `ground_block`, `ground_check_run`,
`instgen`, `ground_join`).

All these methods are off in an ordinary run. The automatic schedule uses the
ground step, the check runs and Inst-Gen in its block of propositional methods
(key `ground_block`, section 9). It uses `ground_join` in runs of the unit
equality schedule (key `gj_auto`).

## 1. The parts

| Part | File | What it does |
| --- | --- | --- |
| The grounder | `Reasoner/prop.c` | makes ground instances of clauses and keeps the table of ground atoms |
| The ground step | `Reasoner/groundsat.c` | gives the ground clauses to the solver, runs the congruence closure, the rounds of matching and the check of the input clauses |
| The matching | `Reasoner/groundmatch.c` | instances by matching against the ground atoms and terms (`ground_match`) |
| The SAT solver | `Picosat/`, `Reasoner/satsolver.c` | PicoSAT 965 (MIT licence, Armin Biere), unchanged; `satsolver.c` holds every call of it |
| Inst-Gen | `Reasoner/instgen.c` and the search loop | instance generation guided by the solver's model (`instgen`) |
| Ground joinability | `Reasoner/gjoin.c` | ground joinability of unit equations (`ground_join`); no SAT solver |

## 2. The data

* **The ground clauses** are in `g->prop_clauses`, a `cvec` of records. A
  ground clause is an array of signed numbers of propositional variables
  (`wg_get_prop_clause_atom()`). Its history record names the source clause
  and the substitution (a constant, or a `$subst` term for several constants,
  `g->prop_subst_term`).
* **The ground atoms.** `g->prop_hash_atoms` maps a ground atom to its
  propositional variable; `g->prop_counter` is the next free number. An entry
  keeps the atom, the constant of its grounding and the variable. An atom of
  the one-constant grounding keeps its variables: a variable stands for the
  constant. `a = b` and `b = a` get the same variable.
* **The set of ground clauses** (`g->ground_clset`, `Reasoner/prop.c`): an
  open-addressing hash set of indexes into `prop_clauses`. The literals of a
  ground clause are sorted by their signed number, so two equal clauses have
  equal arrays (`wr_ground_clset_find()`). A repeated ground clause is dropped.
* **The constants** (`g->ground_consts`, `wr_ground_make_consts()`): a list
  of constants of the input clauses in the order of `ground_const_order`
  (`GROUND_ORDER_*` in `Reasoner/prop.h`). The function counts each constant
  and notes whether it occurs in a question or an assumption clause; the list
  keeps only the constants. With the default order 0 the list has the most
  frequent constant, then the question constants, then the assumption
  constants. Orders 1 and 2 also add the other constants. With `ground_const_pos` a table of
  the argument places (`g->ground_pos_table`) restricts the constants of a
  variable, as in the structural constraints of Schulz (2002).
* **The state of the solver** (`g->ground_sat_state`, `wr_ground_sat_state`
  in `Reasoner/groundsat.c`): the PicoSAT solver, the next index of
  `prop_clauses` to give it, and `srcs`, the ground clause of each solver
  clause, for the proof. It is made at the first use in a run and freed by
  `wr_ground_sat_end()` at the end of the run.
* **The closure and the matcher** keep their arrays in static variables of
  `Reasoner/groundsat.c` and `Reasoner/groundmatch.c`, which live in the
  process: the terms of the closure (`cc_t`), the union-find with the proof
  forest (`cc_par`, `cc_size`, `cc_next`, `cc_pfp`, `cc_pfl`), the use lists,
  the signature table (`cc_sig`), the queue of merges, and for the matcher the
  ground atoms and terms by symbol, with the ones new in the last round.
  `wr_ground_cc_reset()` and `wr_ground_match_reset()` empty them, and a check
  run (`ground_check_run`) starts and ends with `wr_ground_check_reset()`, so
  that a check does not depend on an earlier one.

The tables and arrays come from `sys_malloc` in the process heap. The
records of the ground clauses and their history records are in the term
buffer of the run (`g->queue_termbuf`). PicoSAT gets its
memory through `Reasoner/satsolver.c`, which counts the bytes
(`wr_sat_bytes()`, `wr_sat_max_bytes()`).

## 3. The ground step (`ground_sat`)

1. The grounder makes ground instances of the input clauses, and during the
   search of each kept clause. By default every variable gets the same
   constant: the most frequent constant of the input.
2. While it grounds, a ground unit cuts the literals it makes false and removes
   the clauses it makes true. A clause with `t = t` is dropped, a literal
   `t != t` is removed, and a ground clause made before is dropped.
3. Each distinct ground atom is one propositional variable; `a = b` and
   `b = a` are the same variable.
4. PicoSAT solves the set. "Unsatisfiable" is a proof.

The step runs once per process before the first run (the input check) and at
the end of a run, in the share of the run's time given by the value of
`ground_sat` in percent. With `ground_sat_input_ms` the input check has a time
of its own. A solve with a deadline runs in slices of propagations, and the
clock is read between the slices.

### Where in a run

* **The check of the input clauses** (`Reasoner/rmain.c`). The ground
  instances of the input clauses are the same in every run, so they are
  checked once per process, before its first run: `wr_ground_sat_input_all()`
  and `wr_ground_sat_step()`. With `-parallel` each fork is a process and
  checks once; with `ground_sat_input_ms` only fork 0 checks, with its own
  time. A proof here ends the call before any search.
* **A check run** (`ground_check_run` 1): the run makes only the check of the
  input clauses, from a clean state and without a search
  (`wr_ground_check_run()`); its deadline is the earlier of the run's limit and
  `ground_sat_input_ms`.
* **During the search.** The grounder makes an instance of each kept clause
  (`wr_cl_create_propinst()`, called from the shared final steps of
  `Reasoner/derive.c`). With `ground_inst_kind` or `ground_inst_budget` a
  given clause is grounded again with the limits of an active clause. The
  loop stops at (100-N) % of the time of the run, N the value of `ground_sat`:
  the time check at the top of the loop in `wr_genloop()`
  (`Reasoner/rgenloop.c`) makes this stop. `wr_ground_sat_active()`
  (`Reasoner/groundsat.c`) decides whether the step runs in a run.
* **After the search** (`Reasoner/rmain.c`): `wr_ground_sat_step()` gives the
  new ground clauses to the solver (`wr_ground_sat_add()`) and solves, in the
  rest of the time of the run. With `ground_stages` the later stages follow,
  each with a solve; with `ground_match` the rounds of matching follow, each
  with a solve (`ground_match` 7: one solve after the rounds, which take at
  most four fifths of the time left). `ground_sat_exp` (a test key) gives the
  grounding and the solver times of their own (`wr_ground_sat_exp_step()`).

### Limits

| Limit | Default | Where |
| --- | --- | --- |
| ground clauses of a run (`ground_sat_clauses`) | 100000 | the grounder stops |
| literals of a grounded clause (`ground_sat_max_len`) | 30 | a longer clause is not grounded |
| instances of one clause (`ground_inst_cap`) | 64 | several instances per clause |
| decisions of a solve (`ground_sat_decisions`) | 10000 | at the limit, the solve repeats with a ten times larger limit until the deadline |
| propagations of a slice of a solve with a deadline (`ground_sat_slice`) | 2 million | the clock is read between the slices |
| steps of one matching (`ground_match_steps`) | 100000 | `ground_match` 6 |
| variables without failed-literal probing (`WR_SAT_PLAIN_VARS`) | 1 million | a solve with a deadline and more variables |
| the shortest slice with a ground step (`ground_sat_min_slice`, tenths of a second) | 0: every run | a run with a shorter slice has no ground step |

## 4. More instances per clause

One instance per clause is often too few. These keys make more:

* Limits per clause by the number of its variables (`ground_inst_l`,
  `ground_inst_l1`, `ground_inst_l2`, `ground_inst_lk`) and a cap per clause
  (`ground_inst_cap`).
* The order of the constants (`ground_const_order`): for example the most
  frequent constant, then the constants of the question, then those of the
  assumptions.
* Stages (`ground_stages`): every clause gets one instance first, then the
  tuples of constants stage by stage, with a solve after each stage.
* Splitting before grounding (`ground_split`): a clause with 3 to 20 variables
  is split in two clauses joined by a new predicate `$gsK(V)`, so that each
  part has fewer variables.
* Constants by argument place (`ground_const_pos`) and a pure-literal filter
  on the ground set (`ground_pure`).

## 5. Instances by matching (`ground_match`)

After the first solve, rounds of matching add instances. Values 1 to 6 solve
after each round. Value 7 solves once after the rounds. The rounds do not run
with `ground_stages`:

* 1 to 3: a clause gets the instances in which one literal, all but one, or
  all literals match ground atoms of the other sign.
* 4: the smallest terms with variables (triggers) are matched against the
  ground terms of the set.
* 5: as 4, but modulo the equivalence classes of the congruence closure of the
  last model (E-matching). Without `ground_cc` the closure is not made, and
  value 5 matches as value 4.
* 6: as 5, with a rule that keeps the count of instances polynomial: in one
  matching of a clause, a ground term used at a trigger position for a new
  instance is not used at that position again. `ground_match_steps` limits
  the steps of one matching.
* 7: grounding over the reachable atoms. A clause is read as a rule: its
  negative literals are conditions, its positive literals conclusions. An
  instance is made only when every condition matches an atom that occurs
  positively in the ground set. This is the method of the grounders of answer
  set programming. A variable in no negative literal takes every constant of
  the list. With a function symbol of arity 1 or more in a source clause,
  value 7 makes no instances of that clause.

`ground_trig_noskolem`, `ground_trig_order` and `ground_trig_multi` choose the
trigger terms. `ground_match_steps` limits the work of one matching.

The code is `wr_ground_match_round()` in `Reasoner/groundmatch.c`, called by
`wr_ground_sat_step()` once per round. The matcher keeps the ground atoms with
their signs and, for values 4 to 6, the ground compound terms, in arrays
sorted by the top symbol, with the ones new in the last round apart. A round
matches a literal against the new atoms only (the semi-naive grounding of the
grounders of answer set programming); an equality matches in both orders. An
instance is made by the grounder with a substitution (`g->prop_subst`), as the
other instances. The instances of one clause in one round stop at the budget
of its kind (`ground_inst_budget`, else `ground_inst_cap`). Values 5 and 6
match through the classes of the closure (`wr_ground_cc_ematch()`, as de
Moura and Bjorner): a variable is bound to a class, and an instance takes the
smallest member of each class.

## 6. Congruence closure (`ground_cc`)

When the solver finds a model, the closure takes the equations that are true in
it and computes which ground terms are equal (union-find with a proof forest,
as described by Nieuwenhuis and Oliveras). A contradiction with the model, for
example `a = b` true and `f(a) = f(b)` false, becomes a ground clause such as
`a != b | f(a) = f(b)`, which is true in every interpretation of equality. The
solver then solves again. This repeats until "unsatisfiable", until no
contradiction is left, or until the deadline. `ground_cc_check` compares each
closure with a plain independent computation (a test key).

The loop is `wr_ground_cc_loop()` in `Reasoner/groundsat.c`; one closure is
`cc_check()`, which gives at most `ground_cc_conflicts` (default 1000)
conflict clauses. The terms of the ground set are hash-consed into term ids
(`cc_t`, `cc_hc`). The signature table holds at most one term for each current
signature. A merge removes the entries of the terms whose signature it changes
and inserts them again after the union, as Downey, Sethi and Tarjan describe.
The table is made again when half of its slots are used. The explanation of a
conflict (`cc_explain()`) walks the proof forest and gives the true equalities
that put the two terms into one class. The check of `ground_cc_check` uses its
own union-find and merges, in rounds, the terms of equal signatures until a
round merges nothing; equal class counts mean equal classes.

## 7. Inst-Gen (`instgen`)

* 2: pairs of unifying literals give the instances of both clauses, with no
  resolvent; the ground set goes to PicoSAT.
* 3: guided by the model, as in iProver: a clause takes part with one literal
  that is true in the latest model.
* 4: as 3, with the resolvents of pairs with a unit clause.
* 5: resolution by the strategy's selection and instances by the model, in one
  index; `instgen_ratio` gives the share of each.

`instgen_dismatch` adds dismatching constraints as in iProver: a clause
remembers the substitutions of its instances, and a later unifier that is an
instance of a remembered one is not used. `cnf_eq_axioms` adds the equality
axioms. With `instgen` 3 and 4, equality is then an ordinary predicate: no
paramodulation and no rewriting. With `instgen` 5 paramodulation stays.

**In the loop** (`Reasoner/rgenloop.c`). The pairs of literals come from the
resolution loop of `Reasoner/resolve.c`, which calls
`wr_process_instgen_result()` (`Reasoner/derive.c`) for the instances. With 3
and more, before each pick, `wr_instgen_solver_check()` solves the ground set
when it has grown past 2n+1 clauses (n: the count at the last solve) or after
1400 given clauses, as iProver does; the solve has no decision limit, and the
end of the slice of the run stops it. After a new model,
`wr_instgen_reselect()` gives again the active clauses whose selected literal
is false in it. `wr_instgen_select()` chooses the literal of a picked clause
that is true in the model. With 3 and more there is no factoring (except
with 5) and no forward subsumption of the picked clause.

**The dismatching constraints** (`Reasoner/instgen.c`). A constraint is the
tuple of the values of the variables of a clause, kept as the symbols of the
terms in preorder: a pair (kind, value) per symbol. The test of a new unifier
is a match of two such arrays. The constraints of a clause are in a table by
the clause record (`wr_dm_check()`, `wr_dm_store_last()`), indexed by the first
symbol of the first value; a ground constraint is in a hash by the whole
array. A constraint is stored only when the instance is kept or subsumed, so
an instance dropped by a limit does not block its own instances. The tables
are freed at the start of a run. With `instgen_group`, when one pass of the
given clause meets a partner literal again (up to the names of its
variables), only the partner clause gets an instance; the given clause gets
no second instance of the same form.

**Without `ground_sat`** the old Inst-Gen code writes the ground set to a file
in `/tmp` and calls an external solver (`wr_prop_solve_current()` in
`Reasoner/prop.c`). That solver is not part of gkc. With `ground_sat` the
ground set goes to PicoSAT.

## 8. The interface to PicoSAT

`Reasoner/satsolver.c` holds every call of PicoSAT:

| Function | What it does |
| --- | --- |
| `wr_sat_new(core)` | a new solver; with `core` 1 the trace for the clausal core is on |
| `wr_sat_add_clause(s, lits, n)` | adds a clause of signed variable numbers |
| `wr_sat_solve(s, decision_limit)` | `WR_SAT_SATISFIABLE` (10), `WR_SAT_UNSATISFIABLE` (20) or `WR_SAT_UNKNOWN` (0, a limit) |
| `wr_sat_value(s, var)` | the value of a variable in the model |
| `wr_sat_in_core(s, k)` | 1 when clause k is in the clausal core of a refutation |
| `wr_sat_write_rup(s, file)` | writes the refutation as RUP steps; AVATAR replays them for its proof (`Doc/AVATAR_AND_SPLITTING.md`) |
| `wr_sat_set_deadline(s, clock)` | a solve stops at this `clock()` value; PicoSAT checks it through its interrupt function |
| `wr_sat_set_slice(s, n)`, `wr_sat_set_phase(s, p)` | the propagations of a slice; the default phase (the test key `ground_sat_phase`) |
| `wr_sat_free(s)` | frees the solver |

PicoSAT is built with `-DTRACE`, as E builds it, so that the clausal core is
known. All builds include it: Linux, macOS, Windows and the browser build. The
automatic schedule of the browser build has no ground block (`ground_block` is
0 there by default), but the keys of the ground methods work in a strategy of
the browser build.

## 9. The block in the automatic schedule

The block of propositional methods stands after the 1 s block of the automatic
schedule, with 5 s per run. Its runs depend on the class of the problem: unit
equality, no function symbols, or equality with function symbols; problems
without equality and with function symbols get no block. Most runs of the
block are check runs (`ground_check_run` 1): a check of the input clauses with
the congruence closure and matching, without a search. The table of the runs
is under `ground_block` in `Doc/strategy_reference.md`.

## 10. Proofs

A ground step prints each ground clause of the contradictory set as an
instance of its source clause, and the empty clause as one step from that set:

* plain and JSON: `[inst, 3, c]` (the instance of step 3 with the constant `c`)
  and `[sat, ...]`;
* TPTP: `inference(instantiation,[status(thm),ground_with(c)],['3'])`, and the
  empty clause as `inference(cdclpropres,[status(thm)],[...])`;
* a conflict clause of the congruence closure is a step `[congruence]` with no
  parents, in TPTP `introduced(tautology,[congruence])`: a tautology of the
  equality theory;
* a split clause of `ground_split` prints with the definition of its new
  predicate.

In this example (`Test/sat/g1_instances_unsat.p` with
`-addkeys '{"conj_sym_weight":0,"ground_sat":20}'`) the input check finds the
proof. Steps 6 and 8 are instances that the ground unit 5 simplified, so 5 is
their second parent:

```
 1: [in,a1] q(X0) | p(X0).
 2: [inst, 1, c] q(c) | p(c).
 3: [in,a2] r(X0) | -p(X0).
 4: [in,c] -r(c).
 5: [inst, 4, c] -r(c).
 6: [inst, 3, c, 5] -p(c).
 7: [in,a3] r(X0) | -q(X0).
 8: [inst, 7, c, 5] -q(c).
 9: [sat, 2, 6, 8] false
```

In TPTP step 6 is
`inference(instantiation,[status(thm),ground_with(c)],['3','5'])` and step 9
is `inference(cdclpropres,[status(thm)],['2','6','8'])`.

In December 2026 E and Vampire checked the 93 TPTP proofs of a run of the
ground methods on test problems: both parsed each proof and found it
contradictory.

## 11. Tests

| Folder | What it tests |
| --- | --- |
| `Test/ground/` | the limits, the order of constants, stages, splitting, the pure-literal filter |
| `Test/match/` | the matching values 1 to 7 and the trigger keys |
| `Test/cc/` | the congruence closure |
| `Test/reach/` | the grounding over the reachable atoms |
| `Test/sat/` | the ground step and the status lines |
| `Test/block/` | the block of the automatic schedule |
| `Test/gj/` | ground joinability |

The cases are rows of `Test/regress_cases.tsv`; the folders other than
`Test/block/` and `Test/gj/` have a `README.md` that explains their inputs.
