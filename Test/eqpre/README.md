# Test/eqpre: the keys eq_unfold and flatten_goal

Small unsatisfiable problems for the two preprocessing keys of
`Reasoner/eqpreproc.c` (regress cases `eqpre_*`).

* u1_unfold.p: `eq_unfold 1` unfolds d(X,Y) = f(g(X),Y) into the goal,
  removes the unused definition of e, and leaves the recursive h(X) =
  f(h(X),X).
* u2_alias_cap.p: `eq_unfold 1` with two constants c and d: one alias
  equation is the definition, the other becomes a tautology and is removed;
  big(X) has a right side 21 nodes larger than big(X), above the limit of
  20, and stays.
* g1_flatten.p: `flatten_goal 1` on a goal with the ground subterms g(a)
  (twice, one constant), f(g(a),b) and h(g(a)), in a problem of seven
  clauses.
* g2_small.p: a unit equality problem of three clauses: `flatten_goal 1`
  and 3 leave it (at most five clauses), 2 flattens the goal; the
  automatic mode still sees a unit equality problem.
* g3_vars.p: `flatten_goal 3` with a variable: h(X,X) and f(g(X),$gf0(X))
  become $gf0(X) and $gf1(X); the flat terms g(X) and k(X) stay. Mode 1
  changes nothing.
