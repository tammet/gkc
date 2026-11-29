% The key ground_pure: the repeated pure-literal filter on the ground clauses. The six clauses are
% ground. r occurs only positively, so ~q | r is removed; then q occurs only positively, so p | q
% is removed. The four clauses on s and t stay (s <=> t, s | t, ~s | ~t: unsatisfiable). Without
% the key the solver gets 6 ground clauses, with it 4; both give a proof.
fof(a1, axiom, (p | q)).
fof(a2, axiom, (~q | r)).
fof(a3, axiom, (s | ~t)).
fof(a4, axiom, (t | ~s)).
fof(a5, axiom, (s | t)).
fof(a6, axiom, (~s | ~t)).
