% Test/presat: presat 2: f(X) = Y has a variable on the right side that the
% left side lacks: it is no demodulator, and a2 stays as it is (only for
% -clausify: the problem is not meant to be proved)
cnf(a1, axiom, f(X) = Y).
cnf(a2, axiom, p(f(c),Z) | r(Z)).
cnf(goal, negated_conjecture, ~r(c)).
