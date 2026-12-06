% Own test: p(f(a),g(f(a))) has two instances of f(a); f(a)=b comes late and
% removes the clause once, with one rewritten clause p(b,g(b)).
cnf(c1, axiom, p(f(a),g(f(a)))).
cnf(c2, axiom, q(z1,z2,z3) | f(a)=b).
cnf(c3, axiom, ~q(z1,z2,z3)).
cnf(c4, negated_conjecture, ~r).
