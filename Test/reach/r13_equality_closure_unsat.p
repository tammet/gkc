% Grounding over reachable atoms with function symbols and equality: q(b) is
% reachable, and the goal is about q(f(a)). Reachability does not follow the
% equation f(a) = b; with ground_cc 1 the solve does (congruence), so only that
% form finds the refutation.
cnf(a,axiom,f(a) = b).
cnf(b,axiom,p(b)).
cnf(c,axiom,~p(X) | q(X)).
cnf(goal,negated_conjecture,~q(f(a))).
