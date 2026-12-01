% The ground target p(a) | q(a) | s is an instance of the cutter ~p(X) | q(X),
% not a variant: the variant mode does not cut it, the matching mode does.
cnf(c,axiom,~p(X) | q(X)).
cnf(t,axiom,p(a) | q(a) | s).
