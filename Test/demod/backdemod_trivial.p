% Own test: g(h(a))=g(h(b)) is active; a=b comes late (from c2, c3) and
% rewrites it into g(h(b))=g(h(b)), a true literal: the equation is removed.
cnf(c1, axiom, g(h(a))=g(h(b))).
cnf(c2, axiom, q(z1,z2,z3) | a=b).
cnf(c3, axiom, ~q(z1,z2,z3)).
cnf(c4, negated_conjecture, ~r).
