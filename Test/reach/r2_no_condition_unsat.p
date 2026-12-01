% Grounding over reachable atoms: a clause without a negative literal gets all
% its tuples in the first round. The instance for a refutes the two units.
cnf(a,axiom,p(X) | q(X)).
cnf(b,axiom,~p(a)).
cnf(c,axiom,~q(a)).
cnf(d,axiom,r(b)).
