% An existential quantifier under an equivalence: in the direction p(X) => ?[Y]: q(X,Y) it is
% Skolemized (q(X,sk(X))); in the other direction it is universal (~q(X,Y) | p(X)). Plain CNF: 2 clauses.
fof(a1, axiom, ![X]: (p(X) <=> ?[Y]: q(X,Y))).
fof(a2, axiom, q(a,b)).
fof(c, conjecture, p(a)).
