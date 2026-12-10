% avatar_split_keep: the resolvent p(X) | q(Y) of the first two clauses has two
% parts that share no variable; it is split when it is kept.
cnf(c1,axiom,p(X) | t(Y)).
cnf(c2,axiom,~t(Z) | q(Z)).
cnf(c3,axiom,~p(a)).
cnf(c4,axiom,~q(b)).
