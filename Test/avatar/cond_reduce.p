% avatar_cond_reduce: the component unit p(X) cuts ~p(a) in a clause without
% support; the result r(c) depends on the component.
cnf(c1,axiom,p(X) | q(Y)).
cnf(c2,axiom,~p(a) | r(c)).
cnf(c3,axiom,~q(b) | r(c)).
cnf(c4,axiom,~r(c)).
