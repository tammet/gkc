% Option c of the ground step: the limits of option a by the kind of a clause. The list of
% constants is [d, c, b, a] (the hypotheses h(a) .. h(d); each constant occurs once, and on a tie
% the order of the clause list decides, the reverse of the input).
% With ground_inst_l 4 and ground_inst_kind 0: the 4 ground hypotheses, 4 instances of the axiom
% p(X) | r(X), 4 instances of the question ~q(X): 12 ground clauses at the input check.
% With ground_inst_kind 1: the question (role goal) gets the full limit 4, the other input clause
% (the axiom) half of it, 2: 4 + 2 + 4 = 10 ground clauses. The set is satisfiable.
fof(h1, hypothesis, h(a)).
fof(h2, hypothesis, h(b)).
fof(h3, hypothesis, h(c)).
fof(h4, hypothesis, h(d)).
fof(a1, axiom, ![X]: (p(X) | r(X))).
fof(c, conjecture, ?[X]: q(X)).
