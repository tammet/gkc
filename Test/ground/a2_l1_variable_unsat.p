% The keys ground_inst_l1, ground_inst_l2: of two variables, the one in more literals gets L1 constants. In the third axiom Y
% occurs in three literals, X in one: with ground_inst_l1 2 and ground_inst_l2 1, Y gets [a, b] and
% X gets [a]. The list is [a, b]: a occurs 4 times, b 4 times... a first (t1, t2, t3 make a the most
% frequent: a 5 times, b 4 times). The refutation needs X := a, Y := b: ~p(a,b) | r(b) | s(b) with
% p(a,b), ~r(b), ~s(b). If L1 went to X, the instances would be X in [a, b], Y := a: no refutation.
% Ground clauses: t1(a), t2(a), t3(a), p(a,b), 2 instances of the third axiom, ~r(b), ~s(b): 8.
fof(t1, axiom, t1(a)).
fof(t2, axiom, t2(a)).
fof(t3, axiom, t3(a)).
fof(a1, axiom, p(a,b)).
fof(a2, axiom, ![X,Y]: (~p(X,Y) | r(Y) | s(Y))).
fof(c, conjecture, (r(b) | s(b))).
