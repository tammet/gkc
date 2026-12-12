% The key unit_backsubsume: the unit u(a) makes the clause u(a) | v(b) unusable
% (it subsumes it). The problem is satisfiable: the run ends without a proof.
cnf(c1,axiom,u(a)).
cnf(c2,axiom,u(a) | v(b)).
cnf(c3,axiom,~v(c)).
