% flatten_goal on a unit equality problem of three clauses: both modes make
% the definitions m(e) = $gf0, m($gf0) = $gf1, m($gf1) = $gf2; mode 2 also
% folds the goal. Unsatisfiable.
cnf(a1, axiom, m(m(X)) = X).
cnf(a2, axiom, m(e) = e).
cnf(goal, negated_conjecture, m(m(m(e))) != e).
