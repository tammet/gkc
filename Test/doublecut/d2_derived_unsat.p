% Double cut of a resolvent: p(X) | t(X) | s(a) and ~t(a) | q(a) | u(a) give
% p(a) | q(a) | s(a) | u(a), which the ground cutter ~p(a) | q(a) shortens
% at once only with double_cut_exact 2 (the resolvent keeps its parent's
% literal metadata until it is kept).
cnf(c0,axiom,~p(a) | q(a)).
cnf(c1,axiom,p(X) | t(X) | s(a)).
cnf(c2,axiom,~t(a) | q(a) | u(a)).
cnf(g1,negated_conjecture,~q(a) | v).
cnf(g2,negated_conjecture,~s(a) | v).
cnf(g3,negated_conjecture,~u(a) | v).
cnf(g4,negated_conjecture,~v | ~p(b)).
cnf(g5,negated_conjecture,p(b)).
