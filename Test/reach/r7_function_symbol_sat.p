% Grounding over reachable atoms does nothing when a clause has a function
% symbol: no matching round, and no proof by the check (the problem is
% unsatisfiable; the search proves it).
cnf(a,axiom,p(a)).
cnf(b,axiom,~p(X) | q(f(X))).
cnf(goal,negated_conjecture,~q(f(a))).
