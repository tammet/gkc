% No double cut: the cutter ~p(f(X)) | q(X) would need Y bound to f(X) in the
% target p(Y) | q(a) | s, which is unification in the wrong direction.
cnf(c,axiom,~p(f(X)) | q(X)).
cnf(t,axiom,p(Y) | q(a) | s).
