% eq_unfold: d is defined by d(X,Y) = f(g(X),Y) and used in the axiom and the
% conjecture; e is defined and never used (the definition is removed); h is
% recursive (h(X) = f(h(X),X): no definition). Unsatisfiable.
cnf(def_d, axiom, d(X,Y) = f(g(X),Y)).
cnf(def_e, axiom, e(X) = g(g(X))).
cnf(rec_h, axiom, h(X) = f(h(X),X)).
cnf(ax1, axiom, f(g(X),a) = b).
cnf(goal, negated_conjecture, d(c,a) != b).
