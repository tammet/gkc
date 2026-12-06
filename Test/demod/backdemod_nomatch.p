% Own test: f(X,X)=c unifies with f(U,V) of p(f(U,V)) but does not match it:
% no rewriting. f(X,X)=c comes late.
cnf(c1, axiom, p(f(U,V))).
cnf(c2, axiom, q(z1,z2,z3) | f(X,X)=c).
cnf(c3, axiom, ~q(z1,z2,z3)).
cnf(c4, negated_conjecture, ~r).
