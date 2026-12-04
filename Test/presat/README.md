# Test/presat: the key presat

Small unsatisfiable problems for the input key `presat`
(`wr_presat_clauses` in `Reasoner/analyze.c`); regress cases `presat*`.

* ps_cut.p: presat 1: p(a) cuts ~p(a) of c1 and of the goal, ~s(X) cuts
  s(a), the new unit q(a) cuts ~q(a) of c2 (and the repeated t(a) goes),
  r(X,b) subsumes c3, c4 is a tautology. The goal keeps its role
  (in_goal_count 1).
* ps_demod.p: presat 2: f(g(X)) = X rewrites c1 to c != c | p(a), whose
  c != c goes, and c2 to the tautology b = b; then p(a) cuts c3. With
  presat 1 the unit d1 cuts f(g(c)) != c of c1 and subsumes the unit c2;
  nothing is rewritten.
* dup_demod.p: presat 2 with the variant unit equations a1 and a2: a2 is
  rewritten by a1 to a = a and removed; the removed a2 rewrites nothing, so
  a1 stays and the problem is proved.
* extra_var.p: presat 2: f(X) = Y has a variable on the right side only; it
  is no demodulator, and a2 is not rewritten (only for -clausify).
* deep_4500.p: presat 2 rewrites a ground term of depth 4500 by
  s(s(X)) = X to a (the rewriting keeps no array in the frame of each level).
* unit_cap.p: 1500 ground units of one predicate. The removal of a unit
  that is an instance of another unit stops at its limit of 500000 checks;
  the unit cut still runs and cuts ~p(c1) of c1.
