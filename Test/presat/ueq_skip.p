% Test/presat: unit equality only. presat does nothing (with presat 2 and
% presat_min_clauses 0, f(g(X)) = X would rewrite a2)
cnf(a1,axiom, f(g(X)) = X).
cnf(a2,axiom, a = f(g(b))).
cnf(g1,negated_conjecture, a != b).
