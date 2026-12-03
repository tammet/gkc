% flatten_goal on a unit equality problem of three clauses: mode 1 (and 3)
% leaves it, mode 2 flattens the goal. Unsatisfiable.
cnf(a1, axiom, m(m(X)) = X).
cnf(a2, axiom, m(e) = e).
cnf(goal, negated_conjecture, m(m(m(e))) != e).
