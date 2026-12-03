% flatten_goal takes only ground subterms: the goal f(g(X),h(X,X)) != k(X) has
% none, so nothing is made. Unsatisfiable.
cnf(a1, axiom, f(g(U),V) = k(U)).
cnf(a2, axiom, p(a)).
cnf(a3, axiom, q(b)).
cnf(a4, axiom, r(c)).
cnf(a5, axiom, s(a,b) = c).
cnf(a6, axiom, t(c) = a).
cnf(goal, negated_conjecture, f(g(X),h(X,X)) != k(X)).
