% Equality with a non-unit formula and a commutativity axiom given as a fof formula. Used to see the count of
% commutativity axioms in the print of the schedule; the keys long_auto and gj_auto change only the unit equality
% schedule, so the schedule of this problem has none of their runs. Has a proof.
fof(comm, axiom, ![X,Y]: m(X,Y) = m(Y,X)).
fof(pq, axiom, ![X]: (p(X) => q(X))).
fof(pab, axiom, p(m(a,b))).
fof(goal, conjecture, q(m(b,a))).
