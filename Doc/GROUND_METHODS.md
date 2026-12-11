# Ground and Propositional Methods

gkc has several methods that replace the variables of clauses by ground terms
and give the ground clauses to a SAT solver. This document explains what each
method does, where its code is, how it prints in a proof, and where its tests
are. The keys and their values are in `Doc/strategy_reference.md`
(`ground_sat` and the keys after it, `ground_block`, `ground_check_run`,
`instgen`, `ground_join`).

All these methods are off in an ordinary run. The automatic schedule uses them
in its block of propositional methods (key `ground_block`, section 7).

## 1. The parts

| Part | File | What it does |
| --- | --- | --- |
| The grounder | `Reasoner/prop.c` | makes ground instances of clauses and keeps the table of ground atoms |
| The ground step | `Reasoner/groundsat.c` | gives the ground clauses to the solver, runs the congruence closure, the rounds of matching and the check of the input clauses |
| The matching | `Reasoner/groundmatch.c` | instances by matching against the ground atoms and terms (`ground_match`) |
| The SAT solver | `Picosat/`, `Reasoner/satsolver.c` | PicoSAT 965 (MIT licence, Armin Biere), unchanged; `satsolver.c` holds every call of it |
| Inst-Gen | `Reasoner/instgen.c` and the search loop | instance generation guided by the solver's model (`instgen`) |
| Ground joinability | `Reasoner/gjoin.c` | ground joinability of unit equations (`ground_join`); no SAT solver |

## 2. The ground step (`ground_sat`)

1. The grounder makes ground instances of the input clauses (and, at the end of
   a run, of the kept clauses). By default every variable gets the same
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

## 3. More instances per clause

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

## 4. Instances by matching (`ground_match`)

After the first solve, rounds of matching add instances, with a solve after
each round:

* 1 to 3: a clause gets the instances in which one literal, all but one, or
  all literals match ground atoms of the other sign.
* 4: the smallest terms with variables (triggers) are matched against the
  ground terms of the set.
* 5: as 4, but modulo the equivalence classes of the congruence closure of the
  last model (E-matching). Needs `ground_cc`.
* 6: as 5, with a rule that keeps the count of instances polynomial: a ground
  term used at a trigger position for a new instance is not used there again
  in the round.
* 7: grounding over the reachable atoms. A clause is read as a rule: its
  negative literals are conditions, its positive literals conclusions. An
  instance is made only when every condition matches an atom that occurs
  positively in the ground set. This is the method of the grounders of answer
  set programming.

`ground_trig_noskolem`, `ground_trig_order` and `ground_trig_multi` choose the
trigger terms. `ground_match_steps` limits the work of one matching.

## 5. Congruence closure (`ground_cc`)

When the solver finds a model, the closure takes the equations that are true in
it and computes which ground terms are equal (union-find with a proof forest,
as described by Nieuwenhuis and Oliveras). A contradiction with the model, for
example `a = b` true and `f(a) = f(b)` false, becomes a ground clause such as
`a != b | f(a) = f(b)`, which is true in every interpretation of equality. The
solver then solves again. This repeats until "unsatisfiable", until no
contradiction is left, or until the deadline. `ground_cc_check` compares each
closure with a plain independent computation (a test key).

## 6. Inst-Gen (`instgen`)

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
axioms for such a run; equality is then an ordinary predicate.

## 7. The block in the automatic schedule

The block of propositional methods stands after the 1 s block of the automatic
schedule, with 5 s per run. Its runs depend on the class of the problem: unit
equality, no function symbols, or equality with function symbols; problems
without equality and with function symbols get no block. Most runs of the
block are check runs (`ground_check_run` 1): a check of the input clauses with
the congruence closure and matching, without a search. The table of the runs
is under `ground_block` in `Doc/strategy_reference.md`.

## 8. Proofs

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

E and Vampire check such TPTP proofs: they find each proof contradictory.

## 9. Tests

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
