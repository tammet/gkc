% Grounding over reachable atoms: the atom p(a) is in the start set with a
% negative sign only (the clause ~p(a) | s). A later instance gives it a
% positive sign; from then on it is reachable, and the rule with the condition
% p(X) must take it as a new atom, or the refutation is not reached.
cnf(a,axiom,~p(a) | s).
cnf(b,axiom,q(a)).
cnf(c,axiom,~q(X) | p(X)).
cnf(d,axiom,~p(X) | r(X)).
cnf(goal,negated_conjecture,~r(a)).
