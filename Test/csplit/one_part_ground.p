% clause_split_ground: the clause p(X,Y) | r(a) | s(b) has one part that is
% not ground and two ground literals; it splits only with clause_split_ground.
cnf(c1,axiom,p(X,Y) | r(a) | s(b)).
cnf(c2,axiom,~p(c,d)).
cnf(c3,axiom,~r(a)).
cnf(c4,axiom,~s(b)).
