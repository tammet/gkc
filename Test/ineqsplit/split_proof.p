% A group in which every element is its own inverse is commutative. The goal
% has two ground sides of 3 symbols: with ineq_split 3 it is split into
% p(mult(a,b)) and -p(mult(b,a)) (the first side at a tie).
cnf(left_identity, axiom, mult(e,X) = X).
cnf(left_inverse, axiom, mult(inv(X),X) = e).
cnf(associativity, axiom, mult(mult(X,Y),Z) = mult(X,mult(Y,Z))).
cnf(self_inverse, axiom, mult(X,X) = e).
cnf(goal, negated_conjecture, mult(a,b) != mult(b,a)).
