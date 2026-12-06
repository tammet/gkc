% Own test: the commutativity f(X,Y)=f(Y,X) comes late; with back_demod 2 the
% oriented one of its instances f(a,b)=f(b,a), f(b,a)=f(a,b) rewrites one of
% p(f(a,b)) and p(f(b,a)); with back_demod 1 it rewrites nothing.
cnf(c1, axiom, p(f(a,b))).
cnf(c2, axiom, p(f(b,a))).
cnf(c3, axiom, q(z1,z2,z3) | f(X,Y)=f(Y,X)).
cnf(c4, axiom, ~q(z1,z2,z3)).
cnf(c5, negated_conjecture, ~r).
