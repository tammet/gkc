% Own test: ground joinability (strategy key ground_join). f is
% associative and commutative, with the left commutativity law. The
% equation e1 has two sides that are equal modulo AC; they join in every
% order of the variables, so e1 is discarded when it is picked. In the
% order with W greater than X=Y=Z the right side needs a step at its top
% by left commutativity; the step is allowed because the right side of e1
% (before the merge of X, Y, Z) is a proper instance of the left side of
% left commutativity.
cnf(assoc, axiom, f(f(X,Y),Z) = f(X,f(Y,Z))).
cnf(comm, axiom, f(X,Y) = f(Y,X)).
cnf(lcomm, axiom, f(X,f(Y,Z)) = f(Y,f(X,Z))).
cnf(e1, axiom, f(X,f(Y,f(Z,W))) = f(W,f(Z,f(Y,X)))).
cnf(goal, negated_conjecture, f(a,b) != c).
