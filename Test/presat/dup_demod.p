% Test/presat: presat 2 with two variant unit equations: one of a1, a2 stays
% (a demodulator of a removed clause is not used), and the problem is proved
cnf(a1, axiom, f(g(X)) = a).
cnf(a2, axiom, f(g(Y)) = a).
cnf(a3, axiom, p(f(Z)) | ~q(Z)).
cnf(a4, axiom, q(g(c))).
cnf(goal, negated_conjecture, ~p(a)).
