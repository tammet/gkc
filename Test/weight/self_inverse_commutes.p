% A group in which every element is its own inverse is commutative: a
% unit-equality problem whose pick order the weight keys eq_side_weight and
% eq_rule_div change.
cnf(left_identity, axiom, mult(e,X) = X).
cnf(left_inverse, axiom, mult(inv(X),X) = e).
cnf(associativity, axiom, mult(mult(X,Y),Z) = mult(X,mult(Y,Z))).
cnf(self_inverse, axiom, mult(X,X) = e).
cnf(commutes, negated_conjecture, mult(a,b) != mult(b,a)).
