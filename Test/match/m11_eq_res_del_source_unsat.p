% A clause changed by cnf_eq_res_del is a source of the matching. The rule
% p(X) & Y = X => q(Y) becomes ~p(X) | q(X); its needed instance has X = f(a),
% which the seed (the constants) does not give, so the matching must take the
% changed clause. Unsatisfiable.
fof(a1,axiom,p(f(a))).
fof(a2,axiom,~q(f(a))).
fof(r,axiom,![X,Y]: ((p(X) & Y = X) => q(Y))).
