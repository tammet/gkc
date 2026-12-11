% clause_split_ground: a clause of ground literals only never splits.
cnf(c1,axiom,r(a) | s(b)).
cnf(c2,axiom,~r(a)).
cnf(c3,axiom,~s(b)).
