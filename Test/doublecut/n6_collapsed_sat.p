% The cutter ~p(X,Y) | q(Y) matches the target p(Z,Z) | q(Z) | s with X and Y
% both bound to Z: not a bijection, so the variant mode does not cut, the
% matching mode does.
cnf(c,axiom,~p(X,Y) | q(Y)).
cnf(t,axiom,p(Z,Z) | q(Z) | s).
