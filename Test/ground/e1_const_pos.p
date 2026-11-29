% The key ground_const_pos: constants by argument places (the structural constraints of Schulz).
% p occurs positively only in p(a) and p(b); in ~p(X) | r(X) the variable X is at the place 1 of p
% in a negative literal, so it gets only a and b (r occurs negatively with a variable, ~r(Y), so r
% sets no restriction). The list (freq_question_assumption_rest, no question): c (3 times),
% d (2), then b and a (1 each). In ~r(Y) | q(Y) and ~q(Z) | r(Z) every place has a variable on
% the other side, so Y and Z are not restricted. With ground_inst_l 4: without the key the three
% clauses get 4 instances each: 7 facts + 12 = 19 ground clauses; with the key 7 + 2 + 4 + 4 = 17.
% Satisfiable.
fof(t1, axiom, t1(c)).
fof(t2, axiom, t2(c)).
fof(t3, axiom, t3(c)).
fof(t4, axiom, t4(d)).
fof(t5, axiom, t5(d)).
fof(f1, axiom, p(a)).
fof(f2, axiom, p(b)).
fof(a1, axiom, ![X]: (~p(X) | r(X))).
fof(a2, axiom, ![Y]: (~r(Y) | q(Y))).
fof(a3, axiom, ![Z]: (~q(Z) | r(Z))).
