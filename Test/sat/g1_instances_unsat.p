% The ground step (the key ground_sat): with the constant c for every variable the
% instances p(c) | q(c), ~p(c) | r(c), ~q(c) | r(c) and ~r(c) are unsatisfiable;
% the check of the input clauses before the first run finds it.
fof(a1, axiom, ![X]: (p(X) | q(X))).
fof(a2, axiom, ![X]: (~p(X) | r(X))).
fof(a3, axiom, ![X]: (~q(X) | r(X))).
fof(c, conjecture, r(c)).
