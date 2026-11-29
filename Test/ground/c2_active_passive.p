% The key ground_inst_kind: the counters of the ground clauses by the kind of their clause, on a
% short search (-strategytext with negative_pref, 0.5 s). ground_inst_l 4, the list [d, c, b, a].
% Without the key: every clause with X gets 4 instances; the 2 kept clauses (s(X) | q(X) and
% u(X) | q(X)) 4 each: passive 8 = 2 x 4, active 0 (a given clause is not grounded again).
% With the key: the question ~u(X) | ~v(X) | ~w(X) 4, the 5 other input clauses with X 2 each
% (input 10), a kept clause 1 (passive 2 = the 2 kept clauses), a given kept clause again with
% half the limit, 2, of which 1 is new (active 2); repeated 14: the 6 input clauses with X give
% their 2 tuples again when given (12), the 2 kept clauses their first tuple (2).
fof(h1, hypothesis, h(a)).
fof(h2, hypothesis, h(b)).
fof(h3, hypothesis, h(c)).
fof(h4, hypothesis, h(d)).
fof(a1, axiom, ![X]: (p(X) | q(X))).
fof(a2, axiom, ![X]: (~p(X) | s(X))).
fof(a3, axiom, ![X]: (~q(X) | t(X))).
fof(a4, axiom, ![X]: (~s(X) | u(X))).
fof(a5, axiom, ![X]: (~t(X) | v(X))).
fof(c, conjecture, ?[X]: (u(X) & v(X) & w(X))).
