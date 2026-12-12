% The key unit_variant_hash 1: the unit tables hash a literal with its own
% variable numbers (the first variable of the literal is 1) and test a hit as
% a variant. The unit p(X) cuts the literal ~p(Y) of the clause derived from
% c2 and c3, where Y is the second variable of the clause.
cnf(c1,axiom,p(X)).
cnf(c2,axiom,w | q(Z) | ~p(Y) | r(Y,Z)).
cnf(c3,axiom,~w).
cnf(c4,axiom,~q(b)).
cnf(c5,axiom,~r(c,b)).
