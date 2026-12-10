% clause_split 3: the input clauses do not split; the resolvent p(X) | q(Y)
% of the first two clauses has two parts that share no variable and is split
% when it is picked, before its inferences.
cnf(c1,axiom,p(X) | t(X,Y)).
cnf(c2,axiom,~t(Z,W) | q(W)).
cnf(c3,axiom,~p(a)).
cnf(c4,axiom,~q(b)).
