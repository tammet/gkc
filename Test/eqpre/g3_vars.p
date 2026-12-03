% flatten_goal 3: the goal f(g(X),h(X,X)) != k(X) has variables. g(X) and
% k(X) are flat (2 nodes, 1 variable) and stay; h(X,X) and f(g(X),$gf0(X))
% become $gf0(X) and $gf1(X). Mode 1 changes nothing. Six axioms. Unsatisfiable.
cnf(a1, axiom, f(g(U),V) = k(U)).
cnf(a2, axiom, p(a)).
cnf(a3, axiom, q(b)).
cnf(a4, axiom, r(c)).
cnf(a5, axiom, s(a,b) = c).
cnf(a6, axiom, t(c) = a).
cnf(goal, negated_conjecture, f(g(X),h(X,X)) != k(X)).
