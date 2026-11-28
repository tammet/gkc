% Quantifier inside, satisfiable variant: q(b,a) does not follow.
fof(a1, axiom, ![X]: (p(X) | (![Y]: (q(X,Y) & r(Y))) | (s(X) & t(X)))).
fof(a2, axiom, ~p(a) & ~s(a)).
fof(c, conjecture, q(b,a)).
