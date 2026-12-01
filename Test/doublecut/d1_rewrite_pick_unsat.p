% Double cut at pick after a rewrite: f(a) -> a rewrites p(f(a)) | q(c) | s(c)
% to p(a) | q(c) | s(c), and the cutter ~p(a) | q(c) removes p(a) only on the
% literals as they stand after the rewrite (double_cut_exact 1).
cnf(r,axiom,f(a) = a).
cnf(c,axiom,~p(a) | q(c)).
cnf(t,axiom,p(f(a)) | q(c) | s(c)).
cnf(g1,negated_conjecture,~q(c) | ~s(c)).
cnf(g2,negated_conjecture,s(c) | ~q(c)).
cnf(g3,negated_conjecture,q(c) | ~s(c)).
cnf(g4,negated_conjecture,~p(a) | ~s(c) | w).
cnf(g5,negated_conjecture,~w).
