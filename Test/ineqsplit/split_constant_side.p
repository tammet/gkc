% The only ground side of the goal is the constant a (1 symbol): ineq_split 2
% does nothing, ineq_split 1 splits the goal into p(a) and -p(mult(X,a)).
cnf(idempotence, axiom, mult(X,X) = X).
cnf(goal, negated_conjecture, mult(X,a) != a).
