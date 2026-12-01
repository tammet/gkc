% Grounding over reachable atoms with equality: the negative equation X = Y
% matches c = c, so the rule gives p(a,a), which meets the goal.
cnf(a,axiom,s(a)).
cnf(b,axiom,~s(X) | ~(X = Y) | p(X,Y)).
cnf(goal,negated_conjecture,~p(a,a)).
