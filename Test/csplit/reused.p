% clause_split: the part p(X) of the first two clauses gets one name.
cnf(c1,axiom,p(X) | q(Y)).
cnf(c2,axiom,p(Z) | s(W)).
cnf(c3,axiom,~p(a)).
cnf(c4,axiom,~q(b) | ~s(c)).
