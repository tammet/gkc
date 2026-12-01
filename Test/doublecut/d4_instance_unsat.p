% Double cut by a matching binary: the cutter ~p(X) | q(X) cuts the ground
% target p(a) | q(a) | s only with one-way matching (double_cut_pick_match 2).
cnf(c,axiom,~p(X) | q(X)).
cnf(t,axiom,p(a) | q(a) | s).
cnf(g1,negated_conjecture,~q(a) | r).
cnf(g2,negated_conjecture,~s | r).
cnf(g3,negated_conjecture,~r | ~p(b)).
cnf(g4,negated_conjecture,p(b)).
