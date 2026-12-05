% No equality, without a proof. The automatic schedule has no LPO runs here.
cnf(c1, axiom, p(X) | q(f(X))).
cnf(c2, axiom, ~p(f(X)) | r(X)).
cnf(c3, axiom, ~q(X) | p(f(X))).
cnf(goal, negated_conjecture, ~r(a)).
