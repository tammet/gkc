# The ground step with PicoSAT

Tests of the key `ground_sat` (Reasoner/groundsat.c, Reasoner/prop.c) and of
the interface to PicoSAT (Reasoner/satsolver.c).

* `run_satsolver_test.sh` builds and runs `satsolver_test.c`, the unit test of
  the interface: the clausal core, a model, the decision limit.
* g1: the instances with the constant c are unsatisfiable; the ground step
  proves it (`cdclpropres` from the core, `instantiation` steps).
* g2: `a = b` and `b = a` are one propositional variable.
* g3: a ground `c != c` is left out of its clause; a ground `c = c` makes its
  clause true.
* g4: the instances are satisfiable; the ground step finds no proof.

The regress cases are in `Test/regress_cases.tsv` (names `sat_*`).
* g5: the pigeonhole problem (8 pigeons, 7 holes): a solve ends at a small
  decision limit, and the step solves again with larger limits within its
  share; also the experiment mode (`ground_sat_exp`).
* g6: 800 constants and about a million atoms, so the vectors of the atom
  table of Reasoner/prop.c move when they grow (before the repair the grounder
  stored into the old vector and failed); also the time limits of the
  experiment mode with the stages. The case `sat_g6_many_atoms` expected the
  grounding to stop at its time limit of 2 s (about 1.05 million ground
  clauses); with the walk that makes only the tuples of a stage, the grounding
  reaches 1.5 million in 1.9 s, so the case now has the cap 1.2 million, 4 s,
  and expects the cap (1,200,000 ground clauses) without the time limit.
  The case `sat_g6_input_deadline`: the check of the input clauses with 300 ms
  and limits as large as the list; its grounding stops at the deadline
  (`stat_ground_sat_input_timeouts` 1, about 320,000 ground clauses). Before,
  the grounding of the check did not read its deadline and made the 1.5
  million ground clauses of the cap in about 5 s.
* i1, i2: instance generation without resolvents (`instgen` 2) with the ground
  step. i1: two instances of one pair, closed by unit simplification. i2: three
  pigeons and two holes with the pigeon as a variable; the instances come over
  several given clauses, and PicoSAT refutes the ground set. With `instgen` 1
  (the literals of resolution only) i2 gets no instance for the second hole.
* i2 also with `instgen` 3 (the selection by the model of PicoSAT): 39 instances
  against 36 with `instgen` 2, three solves and two re-selections during the
  search.
* g7: two clauses of 36 literals are needed for the refutation; a ground clause
  longer than `GROUND_SAT_MAX_LEN` reaches the solver (with `instgen` the
  grounder does not skip it). Before the repair the solver got 71 of the 73
  ground clauses and the input check found no proof.
* i3: the equality axioms (`cnf_eq_axioms` 1) with `instgen` 3: a = b and
  p(f(a)) give p(f(b)) only through the congruence axioms of f and p (5 axioms);
  no paramodulation in the run; the axioms print as
  `introduced(tautology,[equality_axiom])`.
* i4: a run without `instgen` has the same search with `cnf_eq_axioms` on and
  off (7 given and 9 kept clauses); with `instgen` 3 the run makes 8 axioms.
* i2 also with `instgen` 4 and 5. With 5 the proof has both kinds of steps:
  9 resolution steps and 4 instances (59 resolvents and 54 instances made).
* i2 with `instgen` 5 and its two pick queues: 10 given clauses from the
  queues of the instances and input clauses, 9 from those of the resolvents.
* `sat_g5_input_no_decision_limit`: g5 in the check of the input clauses with
  its own time and `ground_sat_decisions` 10: the check solves without a
  decision limit (`stat_ground_sat_resolves` 0, no unknown). Before, the first
  solve stopped at the limit and the step solved again with larger limits.
* `sat_g6_input_cap`: g6 with the cap 300,000: the walk and the check stop at
  the cap (`stat_ground_sat_skipped` 1). Before, the walk went on through about
  2.3 million further tuples and counted each one.
* `sat_g5_slices`: g5 in the check with slices of 1,000 propagations
  (`ground_sat_slice`): PicoSAT is called 72 times, keeps its learned clauses
  and its trace between the calls, and the proof with its clausal core is the
  same kind as with one call (E proves all 205 steps).
* i5, i6, i7: dismatching constraints of Inst-Gen (`instgen_dismatch`). i5:
  the clause ~p(X) | q(X) with the partners p(a) and p(a) | r, and a second
  step; one constraint is stored and the proof is found (the selection by the
  model gives no second unifier here, so nothing is blocked). i6: a generated
  binary counter of 6 bits with a goal: as the models change Inst-Gen meets the
  same instances again; without the key 340 instances, with it 114 and 226
  blocked, and the proof is found in both (E proves all 156 steps). A re-selected clause (a new record in the active
  list) uses the constraints of its first record; before that 125 instances
  and 215 blocked. i7: a
  generated reachability problem (16 constants, 39 edges): 38 constraints, the
  proof found. Hand-made problems with a more special instance after a more
  general one did not give a block: the first instance closed the proof at once,
  or the selection by the model chose another literal.
* i6 with `instgen_group` and `instgen_drop_replaced`: the same 114 instances and
  the same ground set (65 ground clauses) as with the constraints alone; the
  grouping skips 5 unifications of the given clause with a partner literal met
  before in the pass, and the old records of re-selected clauses are skipped
  1,069 times as partners (the blocked unifiers 226 to 204).
