% No double cut: the cutter ~p(X) | q(X) needs one binding for both literals,
% and the target p(a) | q(b) | s would need X = a and X = b.
cnf(c,axiom,~p(X) | q(X)).
cnf(t,axiom,p(a) | q(b) | s).
