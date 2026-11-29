% The ground step: with X := c the literal c != c is false and is left out, so the
% ground clause is p(c); with ~p(c) the set is unsatisfiable. The clause
% c = c | q is true and is left out of the ground clauses.
fof(a1, axiom, ![X]: (X != X | p(X))).
fof(a2, axiom, ![X]: (X = X | q(X))).
fof(c, conjecture, p(c)).
