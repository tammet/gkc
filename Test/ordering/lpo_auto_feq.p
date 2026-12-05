% Equality with a non-unit clause, without a proof. Used to see the runs of the automatic schedule (the key
% lpo_auto adds runs with the term ordering LPO after the first twelve runs of the input size bucket).
cnf(assoc, axiom, mult(mult(X,Y),Z) = mult(X,mult(Y,Z))).
cnf(idem, axiom, ~p(X) | mult(X,X) = X).
cnf(pa, axiom, p(a)).
cnf(goal, negated_conjecture, mult(a,b) != mult(b,a)).
