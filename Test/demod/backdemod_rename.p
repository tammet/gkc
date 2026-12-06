% Own test: f(s1(X))=h(X) comes late and matches the left side of the active
% f(s1(Y))=g(Y) by a renaming. With h before g in the precedence (c0 names h
% first) g(Y) is not greater than h(Y): the encompassment test keeps
% f(s1(Y))=g(Y) (stat_bd_encomp_skip). Run with "rewrite":0.
cnf(c0, axiom, s(h(e),g(e))).
cnf(c1, axiom, f(s1(Y))=g(Y)).
cnf(c2, axiom, q(z1,z2,z3) | f(s1(X))=h(X)).
cnf(c3, axiom, ~q(z1,z2,z3)).
cnf(c4, negated_conjecture, p(e)).
