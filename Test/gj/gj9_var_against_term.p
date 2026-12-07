% Own test: k is commutative. For X greater than Y the terms f(Y) and X
% cannot be compared, so e1 must be kept.
cnf(c, axiom, k(X,Y)=k(Y,X)).
cnf(e1, axiom, h(k(X,f(Y)))=h(k(f(Y),X))).
cnf(goal, negated_conjecture, h(a)!=b).
