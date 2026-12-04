% Test/presat: the assumption unit ~p(a) (role hypothesis) cuts p(a) of the
% axiom a1; the new clause q(a) gets the role of the assumption
cnf(a1,axiom, p(a) | q(a)).
cnf(a2,axiom, ~ q(a) | r(a)).
cnf(h1,hypothesis, ~ p(a)).
cnf(g1,negated_conjecture, ~ r(a)).
