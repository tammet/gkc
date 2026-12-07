% Own test: ground joinability (strategy key ground_join). The left
% commutativity law lc2 is equal modulo AC, but no smaller equation joins
% it: a step at the top of a side by left commutativity itself is a
% renaming (not a proper instance), and the tested clause is not in the
% tree of unorientable equations. So lc2 is kept and becomes active.
cnf(assoc, axiom, f(f(X,Y),Z) = f(X,f(Y,Z))).
cnf(comm, axiom, f(X,Y) = f(Y,X)).
cnf(lc2, axiom, f(U,f(V,W)) = f(V,f(U,W))).
cnf(goal, negated_conjecture, f(a,b) != c).
