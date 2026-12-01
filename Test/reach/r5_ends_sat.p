% Grounding over reachable atoms: a satisfiable set. The rounds end when no
% atom gets a positive sign, and the solve finds a model: no proof.
cnf(a,axiom,p(a)).
cnf(b,axiom,~p(X) | q(X)).
cnf(c,axiom,~q(b)).
