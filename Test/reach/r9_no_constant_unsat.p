% Grounding over reachable atoms on a problem without a constant: the grounder
% puts its one constant for every variable, so the full grounding is one
% instance of every clause, made in the first round.
cnf(a,axiom,p(X)).
cnf(b,axiom,~p(X) | q(X)).
cnf(goal,negated_conjecture,~q(X)).
