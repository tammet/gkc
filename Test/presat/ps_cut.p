% Test/presat: presat 1: unit cut chains (p(a) cuts ~p(a) of c1, then q(a)
% cuts ~q(a) of c2), unit subsumption (r(a,b) is an instance of r(X,b)),
% a repeated literal and a tautology are removed; the goal keeps its role
cnf(u1, axiom, p(a)).
cnf(c1, axiom, ~p(a) | q(a) | s(a)).
cnf(u2, axiom, ~s(X)).
cnf(c2, axiom, ~q(a) | t(a) | t(a)).
cnf(u3, axiom, r(X,b)).
cnf(c3, axiom, r(a,b) | m(a)).
cnf(c4, axiom, m(X) | ~m(X)).
cnf(goal, negated_conjecture, ~t(a) | ~p(a)).
