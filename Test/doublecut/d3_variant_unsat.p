% Double cut by a variant: the cutter ~p(X) | q(X) and the target
% m(Z) | p(Y) | q(Y), where the shared variable has another slot.
cnf(c,axiom,~p(X) | q(X)).
cnf(t,axiom,m(Z) | p(Y) | q(Y)).
cnf(g1,negated_conjecture,~m(b)).
cnf(g2,negated_conjecture,~q(b)).
