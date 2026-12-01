% Grounding over reachable atoms: Y is in no negative literal, so it takes
% every constant of the list; the instance with Y = b meets the goal.
cnf(a,axiom,p(a)).
cnf(b,axiom,~p(X) | r(X,Y)).
cnf(c,axiom,s(b)).
cnf(goal,negated_conjecture,~r(a,b)).
