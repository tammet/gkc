% Own test: with LPO and the precedence arity, f(c,c)=g(g(g(c))) is oriented
% f(c,c) > g(g(g(c))) and rewrites p(f(c,c),k(k(k(d)))) into the heavier
% p(g(g(g(c))),k(k(k(d)))); the limit max_weight between the two weights does
% not apply to a rewritten clause: the clause is removed. The equation is
% derived in two steps (c2, c3, c4), after the clause c1 is active.
cnf(c1, axiom, p(f(c,c),k(k(k(d))))).
cnf(c2, axiom, s1(z1,z2,z3) | s2(z1,z2,z3) | f(c,c)=g(g(g(c)))).
cnf(c3, axiom, ~s1(z1,z2,z3)).
cnf(c4, axiom, ~s2(z1,z2,z3)).
cnf(c5, negated_conjecture, ~r).
