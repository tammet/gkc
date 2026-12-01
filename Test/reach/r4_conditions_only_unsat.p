% Grounding over reachable atoms: a clause of negative literals only is
% instantiated by the same matching as a rule.
cnf(a,axiom,p(a)).
cnf(b,axiom,q(a)).
cnf(c,axiom,p(b)).
cnf(goal,negated_conjecture,~p(X) | ~q(X)).
