% Own test: ground joinability (strategy key ground_join). f is only
% commutative. The left commutativity law e1 does not follow by ordered
% rewriting with commutativity (associativity is missing), so e1 is kept.
% (With associativity and commutativity gkc derives left commutativity
% itself early, so that set cannot show the kept case.)
cnf(comm, axiom, f(X,Y) = f(Y,X)).
cnf(e1, axiom, f(X,f(Y,Z)) = f(Y,f(X,Z))).
cnf(goal, negated_conjecture, f(a,b) != c).
