% Two binaries cut the target p(f(a),h(h(h(b)))) | q(f(a)) | s with
% double_cut_pick_match 2: ~p(X,h(h(h(b)))) | q(X) and ~p(f(Y),Z) | q(f(Y)).
% The deeper c1 is picked and filed after c2, so c2 cuts, although c1 is the
% first input clause.
cnf(c1,axiom,~p(X,h(h(h(b)))) | q(X)).
cnf(c2,axiom,~p(f(Y),Z) | q(f(Y))).
cnf(t,axiom,p(f(a),h(h(h(b)))) | q(f(a)) | s).
cnf(g1,negated_conjecture,~q(f(a)) | r).
cnf(g2,negated_conjecture,~s | r).
cnf(g3,negated_conjecture,~r | ~m(b)).
cnf(g4,negated_conjecture,m(b)).
