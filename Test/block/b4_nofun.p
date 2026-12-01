% No function symbols and no equality: the block has the cvc5-style check, the
% grounding over the reachable atoms, the grounding with all constants in
% stages (the full grounding is small) and Inst-Gen with dismatching
% constraints. Unsatisfiable.
cnf(a,axiom,~p(X) | q(X)).
cnf(b,axiom,p(c)).
cnf(c,axiom,p(d)).
cnf(g,negated_conjecture,~q(c)).
