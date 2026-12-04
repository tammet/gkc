# Test/eqpre: the keys eq_unfold, flatten_goal and eqpre_auto

Small unsatisfiable problems for the run keys of `Reasoner/eqpreproc.c`
(regress cases `eqpre_*`). With `-clausify` the keys of the top level change
the printed clauses; in the search they are run keys.

* u1_unfold.p: `eq_unfold 1` unfolds d(X,Y) = f(g(X),Y) into the goal,
  removes the unused definition of e, and leaves the recursive h(X) =
  f(h(X),X).
* u2_alias_cap.p: `eq_unfold 1` with two constants c and d: one alias
  equation is the definition, the other becomes a tautology and is removed;
  big(X) has a right side 21 nodes larger than big(X), above the limit of
  20, and stays.
* u3_unfold2.p: `eq_unfold 2` leaves the curried app2(X,Y) =
  happ(happ(c,X),Y) (rule A) and grow(X), which grows by 12 nodes (rule B,
  at most 10); both modes unfold sq(X) = m(X,X). Mode 1 unfolds all three.
* g1_flatten.p: `flatten_goal` on a goal with the ground subterms g(a)
  (twice, one constant), f(g(a),b) and h(g(a)): mode 1 adds the three
  definitions and keeps the goal clause, mode 2 also folds it to $gf1 !=
  $gf2. With conj_sym_weight the query symbols are those of the goal and
  the three $gfK.
  A strategy of two runs, the first with the keys, the second without:
  the second run takes the clause list of the database.
* g2_small.p: a unit equality problem of three clauses; both modes make the
  definitions, and the automatic mode still sees a unit equality problem.
* g3_vars.p: a goal without a ground compound subterm: nothing is made.
* g4_sine.p: `flatten_goal 2` in a run with `"sine":1`: the folded goal
  clause and the definitions exist only in the clause list of the run; they
  take the SInE values of their sources (the definitions 1), so they are
  not dropped.

The key `eqpre_auto` 1 (the default; read before the input is parsed, from
the top level of a strategy text or of -addkeys; 0 turns it off) puts the run
keys into the automatic schedule (`make_auto_guide` in `Reasoner/analyze.c`, `make_guide` in
`Reasoner/makeguide.c`); the `eqpre_auto_*` cases read the printed schedule:

* g2_small.p (unit equality, 3 clauses, up to 5): eq_unfold 2 on every run,
  4 runs with flatten_goal 2 after the first nine runs of each iteration.
* g1_flatten.p (unit equality, 7 clauses, from 6 to 15): eq_unfold 2 and
  flatten_goal 2 on every run, 4 runs without flatten_goal after the first
  nine runs of an iteration, the last one also without eq_unfold.
* u5_ueq_large.p (unit equality, 18 clauses, from 16 on): eq_unfold 2 on
  every run, 6 runs with flatten_goal 2 after the first nine runs of an
  iteration (the last two only in the first three iterations).
* u4_ueq_noflat.p (unit equality without a ground compound goal term):
  eq_unfold 2 on every run, no flatten_goal.
* f1_feq_small.p (equality, not unit equality, 4 clauses, under 50):
  flatten_goal 1 on every run except the ground block.
* f2_feq_large.p (54 clauses) and g3_vars.p (no ground compound goal term):
  the schedule is unchanged.

Each clause list of a strategy numbers its own `$gfK` (the numbers go on from
list to list), so a proof of a run in a strategy of several lists can name
other `$gfK` constants than the same run alone.

The automatic schedule of eqpre 4 with SInE runs (u5_ueq_large.p, the case
`eqpre_auto_ueq_large_end`) is the longest one of unit equality: 45 to 50 KB
of the 74576 bytes that `make_auto_guide` allocates. `make_guide_add_keys` and
the eqpre runs write only when the text fits; the unit test
`run_guide_bound_test.sh` (`sh Test/eqpre/run_guide_bound_test.sh` from the
gkc folder) checks this with buffers that are too small by construction.
