% eq_unfold 2 against 1: app2(X,Y) = happ(happ(c,X),Y) is a curried
% definition (the binary happ nested in happ: rule A of mode 2), and
% grow(X) = f(...f(X)...) with 13 f grows by 12 nodes (more than 10: rule B of
% mode 2). Mode 1 unfolds both, mode 2 neither; sq(X) = m(X,X) is unfolded by
% both. Unsatisfiable.
cnf(def_app2, axiom, app2(X,Y) = happ(happ(c,X),Y)).
cnf(def_grow, axiom, grow(X) = f(f(f(f(f(f(f(f(f(f(f(f(f(X)))))))))))))).
cnf(def_sq, axiom, sq(X) = m(X,X)).
cnf(ax1, axiom, p(app2(a,b), grow(a), sq(a))).
cnf(goal, negated_conjecture, ~p(happ(happ(c,a),b), f(f(f(f(f(f(f(f(f(f(f(f(f(a))))))))))))), m(a,a))).
