% The goal has no ground side: ineq_split does nothing.
cnf(right_identity, axiom, mult(X,e) = X).
cnf(goal, negated_conjecture, mult(X,e) != X).
