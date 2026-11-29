% The axioms of f8_eq_res_del_unsat.p; p(b) does not follow (a model with a != b and p false at b).
fof(a1, axiom, ![X]: (X != a | p(X))).
fof(a2, axiom, ![X,Y]: ((X != f(Y) | Y != b) | q(X,Y))).
fof(a3, axiom, ![X]: (X != f(X) | r(X))).
fof(a4, axiom, (a != b | s)).
fof(a5, axiom, (r(c) | t)).
fof(c, conjecture, p(b)).
