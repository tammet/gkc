% Equality resolution with deletion (the switch cnf_eq_res_del): an input clause X != t | C,
% X not in t, becomes C with t for X. a1: one such literal, p(a); a2: two, q(f(b),b) in two steps;
% a3: X occurs in f(X), the clause stays; a4: the ground a != b stays. 6 clauses, 13 literals;
% with the switch: 10 literals (3 removed in 2 clauses).
fof(a1, axiom, ![X]: (X != a | p(X))).
fof(a2, axiom, ![X,Y]: ((X != f(Y) | Y != b) | q(X,Y))).
fof(a3, axiom, ![X]: (X != f(X) | r(X))).
fof(a4, axiom, (a != b | s)).
fof(a5, axiom, (r(c) | t)).
fof(c, conjecture, (p(a) & q(f(b),b))).
