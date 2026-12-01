% The block of propositional methods: a problem without function symbols and
% without a ground clause. The cvc5-style check starts from the ground clauses
% only, so its seed is empty and the run ends at once with no ground clause;
% the grounding over the reachable atoms (all tuples of p(X)) then gives the
% proof.
cnf(a,axiom,~p(X) | q(X)).
cnf(b,axiom,p(X)).
cnf(g,negated_conjecture,~q(X)).
