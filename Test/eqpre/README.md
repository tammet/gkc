# Test/eqpre: the keys eq_unfold, flatten_goal and goal_term_weight

Small unsatisfiable problems for the run keys of `Reasoner/eqpreproc.c` and
`Reasoner/conjweight.c` (regress cases `eqpre_*`). With `-clausify` the keys
of the top level change the printed clauses; in the search they are run keys.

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
  the three $gfK. `goal_term_weight` finds the three ground goal terms.
  A strategy of two runs, the first with the keys, the second without:
  the second run takes the clause list of the database.
* g2_small.p: a unit equality problem of three clauses; both modes make the
  definitions, and the automatic mode still sees a unit equality problem.
* g3_vars.p: a goal without a ground compound subterm: nothing is made.
* g4_sine.p: `flatten_goal 2` in a run with `"sine":1`: the folded goal
  clause and the definitions exist only in the clause list of the run; they
  take the SInE values of their sources (the definitions 1), so they are
  not dropped.

Each clause list of a strategy numbers its own `$gfK` (the numbers go on from
list to list), so a proof of a run in a strategy of several lists can name
other `$gfK` constants than the same run alone.
