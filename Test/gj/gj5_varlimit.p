% Own test: ground joinability (strategy key ground_join). The equation e1
% has six variables, over the limit of five, so it is not tested (skipped).
cnf(assoc, axiom, f(f(X,Y),Z) = f(X,f(Y,Z))).
cnf(comm, axiom, f(X,Y) = f(Y,X)).
cnf(lcomm, axiom, f(X,f(Y,Z)) = f(Y,f(X,Z))).
cnf(e1, axiom, f(X1,f(X2,f(X3,f(X4,f(X5,X6))))) = f(X6,f(X5,f(X4,f(X3,f(X2,X1)))))).
cnf(goal, negated_conjecture, f(a,b) != c).
