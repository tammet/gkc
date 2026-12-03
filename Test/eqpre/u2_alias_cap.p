% eq_unfold: one of c = d and d = c is the definition of a constant (the other
% becomes a tautology and is removed); big(X) has a right side 21 nodes larger
% than big(X) (more than 20: no definition). Unsatisfiable.
cnf(alias, axiom, c = d).
cnf(back, axiom, d = c).
cnf(big, axiom, big(X) = f(f(f(f(f(f(f(f(f(f(f(f(f(f(f(f(f(f(f(f(f(f(X))))))))))))))))))))))).
cnf(ax, axiom, big(d) = g(d)).
cnf(goal, negated_conjecture, big(c) != g(d)).
