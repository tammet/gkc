% Own test: f(c,c,c)=g(g(g(c))) (KBO: weight 4 against 4, the precedence
% orients it) rewrites p(f(c,c,c)) into the deeper p(g(g(g(c)))); the limit
% max_depth 3 does not apply to a rewritten clause: p(f(c,c,c)) is removed.
cnf(c1, axiom, p(f(c,c,c))).
cnf(c2, axiom, q(z1,z2,z3) | f(c,c,c)=g(g(g(c)))).
cnf(c3, axiom, ~q(z1,z2,z3)).
cnf(c4, negated_conjecture, ~r).
