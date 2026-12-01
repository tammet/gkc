% Grounding over reachable atoms with a function symbol: p(f(X)) follows from
% p(X), so the reachable atoms p(a), p(f(a)), p(f(f(a))), ... have no end. The
% goal needs q(f(f(f(a)))), which needs p(f(f(f(a)))) to be reachable, an atom
% of depth 3: with ground_reach_depth 2 no proof, with 3 a proof; without the
% key the value does nothing.
cnf(a,axiom,p(a)).
cnf(b,axiom,~p(X) | p(f(X))).
cnf(c,axiom,~p(X) | q(X)).
cnf(goal,negated_conjecture,~q(f(f(f(a))))).
