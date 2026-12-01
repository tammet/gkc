% Satisfiable (p and q true): one pass may cut p | q to a unit with one of the
% cutters ~p | q and ~q | p, but the two literals must not remove each other.
cnf(c1,axiom,~p | q).
cnf(c2,axiom,~q | p).
cnf(t,axiom,p | q).
cnf(u,axiom,p | q | r).
