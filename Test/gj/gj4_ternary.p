% Own test: ground joinability (strategy key ground_join). t is invariant
% under the rotation of its arguments (u). The equation e1 (the rotation
% the other way) follows: an oriented instance of u moves a rotation to
% one with a smaller first argument, so both sides of e1 rewrite to the
% same rotation in every order of X, Y, Z, and e1 is discarded.
cnf(u, axiom, t(X,Y,Z) = t(Y,Z,X)).
cnf(e1, axiom, g(t(X,Y,Z)) = g(t(Z,X,Y))).
cnf(goal, negated_conjecture, g(a) != b).
