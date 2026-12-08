% Unit equality with a commutativity axiom given as a fof formula, so that it is a clause f(X,Y)=f(Y,X) only after
% clausification. Used to see the count of commutativity axioms and the runs of the key gj_auto in the automatic
% schedule. Has a proof: the goal is an instance of commutativity after one step by the unit law.
fof(comm, axiom, ![X,Y]: plus(X,Y) = plus(Y,X)).
fof(unit, axiom, ![X]: plus(X,zero) = X).
fof(goal, conjecture, plus(zero,a) = a).
