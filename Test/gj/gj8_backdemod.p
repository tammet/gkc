% Own test: ground joinability (strategy key ground_join 2) with back_demod.
% The equation e is kept when it is picked (c1 and c2 differ). The equation
% c2=c1 is derived late (from the heavy clauses c3 and c5); back_demod
% rewrites e with it into an equation whose first arguments are equal
% modulo left commutativity and whose second arguments are the same, so
% its sides join and the rewritten form is discarded before the keep.
cnf(comm, axiom, f(X,Y) = f(Y,X)).
cnf(lcomm, axiom, f(X,f(Y,Z)) = f(Y,f(X,Z))).
cnf(e, axiom, g(f(X,f(Y,Z)),m(c1)) = g(f(Y,f(X,Z)),m(c2))).
cnf(c3, axiom, q(p(p(p(p(p(p(p(p(p(p(p(p(z1))))))))))))) | c2 = c1).
cnf(c5, axiom, ~q(p(p(p(p(p(p(p(p(p(p(p(p(z1)))))))))))))).
cnf(goal, negated_conjecture, g(a,b) != b).
