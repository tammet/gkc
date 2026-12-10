% clause_split 3 with clause_split_ground 1: the input clauses do not split;
% the resolvent p(X) | r(a) of the first two clauses has one part that is not
% ground and a ground literal, and is split when it is picked. The proof
% uses the split. The definition clause gkc_split_1 | p(X) is not split again
% at its pick: a name is not a ground literal for clause_split_ground.
cnf(c1,axiom,p(X) | t(X,a)).
cnf(c2,axiom,~t(Y,Z) | r(Z)).
cnf(c3,axiom,~p(b)).
cnf(c4,axiom,~r(a) | s(a,a)).
cnf(c5,axiom,~s(U,U)).
