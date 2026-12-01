% Grounding over reachable atoms with function symbols: Y is in no negative
% literal, so it takes the constants and the ground compound terms of the
% reachable atoms; the instance with Y = f(a) meets the goal.
cnf(a,axiom,p(f(a))).
cnf(b,axiom,~p(X) | q(X,Y)).
cnf(goal,negated_conjecture,~q(f(a),f(a))).
