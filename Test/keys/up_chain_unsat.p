% The keys unit_propagate and unit_backsubsume: a chain of unit cuts.
% ~r(a) cuts c2 to ~q(a), which cuts c1 to p(a), which cuts c4 to s, which
% meets ~s. c6 has the literal ~r(a) of the same sign as the unit ~r(a):
% unit_backsubsume makes it unusable.
cnf(c1,axiom,p(a) | q(a)).
cnf(c2,axiom,~q(a) | r(a)).
cnf(c3,axiom,~r(a)).
cnf(c4,axiom,~p(a) | s).
cnf(c5,axiom,~s).
cnf(c6,axiom,~r(a) | t(a)).
