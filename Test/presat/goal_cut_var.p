% Test/presat: as goal_cut.p, with variables: the goal unit ~p(Y) cuts p(X) of
% the axiom a1, and q(X) gets the role of the goal
cnf(a1,axiom, p(X) | q(X)).
cnf(a2,axiom, ~ q(a) | r(a)).
cnf(a3,axiom, ~ r(a)).
cnf(a4,axiom, s(b)).
cnf(g1,negated_conjecture, ~ p(Y)).
