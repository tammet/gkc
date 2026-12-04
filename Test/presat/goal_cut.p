% Test/presat: the goal unit ~p(a) cuts p(a) of the axiom a1. The new clause
% q(a) gets the role of the goal, so the goal content stays in the set of
% support: with query_focus the problem is proved
cnf(a1,axiom, p(a) | q(a)).
cnf(a2,axiom, ~ q(a) | r(a)).
cnf(a3,axiom, ~ r(a)).
cnf(a4,axiom, s(b)).
cnf(g1,negated_conjecture, ~ p(a)).
