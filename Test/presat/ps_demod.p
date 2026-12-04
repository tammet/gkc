% Test/presat: presat 2: the demodulator f(g(X)) = X rewrites c1 to
% a != b | p(a), whose u != u ... and c2 to b = b (a tautology); then
% the unit ~p(a) is cut by p(a)
cnf(d1, axiom, f(g(X)) = X).
cnf(c1, axiom, f(g(c)) != c | p(f(g(a)))).
cnf(c2, axiom, f(g(b)) = b).
cnf(c3, axiom, ~p(a) | q(a)).
cnf(goal, negated_conjecture, ~q(a)).
