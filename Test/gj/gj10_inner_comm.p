% Own test: f is commutative. e1 joins by a step below the top in every
% order of X and Y: it must be discarded.
cnf(c, axiom, f(X,Y)=f(Y,X)).
cnf(e1, axiom, g(f(X,Y),Z)=g(f(Y,X),Z)).
cnf(goal, negated_conjecture, g(a,a)!=b).
