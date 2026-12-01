% No function symbols, with equality: the block has the cvc5-style check and
% the grounding with all constants in stages, no Inst-Gen. Unsatisfiable.
cnf(a,axiom,~p(X) | X = c).
cnf(b,axiom,p(d)).
cnf(c,axiom,q(c)).
cnf(g,negated_conjecture,~q(d)).
