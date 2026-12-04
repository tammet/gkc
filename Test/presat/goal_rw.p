% Test/presat: presat 2 rewrites the axiom a1 by the goal unit equation
% f(c) = d to p(d) | q; the new clause gets the role of the goal
cnf(a1,axiom, p(f(c)) | q).
cnf(a2,axiom, ~ q | r).
cnf(a3,axiom, ~ r).
cnf(g1,negated_conjecture, f(c) = d).
cnf(g2,negated_conjecture, ~ p(d)).
