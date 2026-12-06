% Own test: back_demod rewrites a left side (a proper subterm) and a right
% side. The equation g(b)=c is derived late (from c3 and c5), after the two
% other equations are active.
cnf(c1, axiom, f(g(b))=d).
cnf(c2, axiom, k(m(n))=g(b)).
cnf(c3, axiom, q(z1,z2,z3) | g(b)=c).
cnf(c5, axiom, ~q(z1,z2,z3)).
cnf(c4, negated_conjecture, k(m(n))!=e).
