% The ground step: the instances with c, p(c) | q(c) and ~p(c), are satisfiable;
% the ground step finds no proof, and the conjecture does not follow.
fof(a1, axiom, ![X]: (p(X) | q(X))).
fof(a2, axiom, ~p(c)).
fof(c, conjecture, r(c)).
