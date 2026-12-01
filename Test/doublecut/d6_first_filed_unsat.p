% Two binaries cut the target p(f(a),b) | q(f(a)) | s with double_cut_pick_match 2:
% ~p(X,b) | q(X) and ~p(f(Y),Z) | q(f(Y)); neither subsumes the other. The
% lookup finds ~p(f(Y),Z) | q(f(Y)) by an earlier key, but the binary filed
% first cuts: c1, the first input clause.
cnf(c1,axiom,~p(X,b) | q(X)).
cnf(c2,axiom,~p(f(Y),Z) | q(f(Y))).
cnf(t,axiom,p(f(a),b) | q(f(a)) | s).
cnf(g1,negated_conjecture,~q(f(a)) | r).
cnf(g2,negated_conjecture,~s | r).
cnf(g3,negated_conjecture,~r | ~m(b)).
cnf(g4,negated_conjecture,m(b)).
