% The key ground_const_pos on derived clauses (a short search, -strategytext negative_pref, 0.5 s).
% The search resolves ~p(X) | q(X,Y) with p(a) and p(b) to q(a,Y) and q(b,Y); their Y is at the
% place 2 of q in a positive literal, and q occurs negatively only in ~q(U,a) | r(U), with a at
% that place: Y gets only a. The instances of the kept clauses are repeats of ground clauses that
% the input clause ~p(X) | q(X,Y) gave (cut by p(a), p(b)), so the counter of the restricted
% variables shows the key: with it 5 (X and Y of ~p(X) | q(X,Y); the variable of the question
% ~s(X) | ~r(X), restricted to no constant since s occurs only negatively; the Y of the two kept
% clauses), without it 0.
fof(t1, axiom, t1(c)).
fof(t2, axiom, t2(c)).
fof(t3, axiom, t3(c)).
fof(t4, axiom, t4(d)).
fof(t5, axiom, t5(d)).
fof(f1, axiom, p(a)).
fof(f2, axiom, p(b)).
fof(a1, axiom, ![X,Y]: (~p(X) | q(X,Y))).
fof(a2, axiom, ![U]: (~q(U,a) | r(U))).
fof(c, conjecture, ?[X]: (r(X) & s(X))).
