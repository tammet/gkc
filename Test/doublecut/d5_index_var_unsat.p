% Double cut by a matching binary whose literal has a variable at an indexed
% argument place: the cutter ~p(X,f(Y)) | q(Y) cuts p(g(a),f(b)) | q(b) | s
% (X := g(a), Y := b) with double_cut_pick_match 2.
cnf(c,axiom,~p(X,f(Y)) | q(Y)).
cnf(t,axiom,p(g(a),f(b)) | q(b) | s).
cnf(g1,negated_conjecture,~q(b) | r).
cnf(g2,negated_conjecture,~s | r).
cnf(g3,negated_conjecture,~r | ~m(b)).
cnf(g4,negated_conjecture,m(b)).
