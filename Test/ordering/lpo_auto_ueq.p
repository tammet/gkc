% Unit equality without a proof: associativity does not give commutativity. Used to see the runs of the automatic
% schedule (the key lpo_auto adds runs with the term ordering LPO after the first nine runs).
cnf(assoc, axiom, mult(mult(X,Y),Z) = mult(X,mult(Y,Z))).
cnf(goal, negated_conjecture, mult(a,b) != mult(b,a)).
