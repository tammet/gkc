% clause_split: three parts p(X), q(Y,Y) and r(Z) | s(Z).
cnf(c1,axiom,p(X) | q(Y,Y) | r(Z) | s(Z)).
cnf(c2,axiom,~p(a)).
cnf(c3,axiom,~q(b,b)).
cnf(c4,axiom,~r(X) | t(X)).
cnf(c5,axiom,~t(c)).
cnf(c6,axiom,~s(c)).
