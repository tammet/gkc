% Test/eqpre: the key eqpre_auto, equality, not unit equality, 4 clauses, a ground goal term
cnf(a1, axiom, ~p(X) | f(X) = g(X)).
cnf(a2, axiom, p(a)).
cnf(a3, axiom, g(X) = h(X)).
cnf(goal, negated_conjecture, f(a) != h(a)).
