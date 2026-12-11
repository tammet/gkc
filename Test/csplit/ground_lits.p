% clause_split: the ground literal r(a) stays in the clause of names.
cnf(c1,axiom,p(X) | q(Y) | r(a)).
cnf(c2,axiom,~p(a)).
cnf(c3,axiom,~q(b)).
cnf(c4,axiom,~r(a)).
