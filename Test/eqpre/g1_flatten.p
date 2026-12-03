% flatten_goal: the goal f(g(a),b) != h(g(a)) has the ground subterms g(a)
% (twice: one constant), f(g(a),b) and h(g(a)). Six axioms, so mode 1
% applies. Unsatisfiable: f(X,b) = h(X).
cnf(a1, axiom, f(X,b) = h(X)).
cnf(a2, axiom, k(X,X) = X).
cnf(a3, axiom, k(a,b) = c).
cnf(a4, axiom, m(c) = c).
cnf(a5, axiom, m(m(X)) = X).
cnf(a6, axiom, n(X) = m(X)).
cnf(goal, negated_conjecture, f(g(a),b) != h(g(a))).
