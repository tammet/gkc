% Existential under an equivalence, satisfiable variant: q(a,a) does not follow from p(a).
fof(a1, axiom, ![X]: (p(X) <=> ?[Y]: q(X,Y))).
fof(a2, axiom, p(a)).
fof(c, conjecture, q(a,a)).
