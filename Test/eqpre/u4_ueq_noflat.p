% Test/eqpre: the key eqpre_auto, unit equality without a ground compound goal term
cnf(a1, axiom, a = b).
cnf(a2, axiom, b = c).
cnf(a3, axiom, f(X) = X).
cnf(goal, negated_conjecture, a != c).
