% The self test of LPO with the precedence "unary_first": the constants
% smallest, the unary symbols greatest, the others between; in a class fewer
% occurrences is greater. So i, h and s are above m and p, and e is the smallest.
% ordl(A,B,R): the result R for A against B (1 A greater, 2 B greater, 3 neither).
cnf(t1, axiom, term(m(e,e))).
cnf(t2, axiom, term(m(X,e))).
cnf(t3, axiom, term(p(X,Y))).
cnf(t4, axiom, term(i(e))).
% the inverse of a product, and a homomorphism: the unary symbol on top is greater
cnf(c1, axiom, ordl(i(m(X,Y)),m(i(Y),i(X)),1)).
cnf(c2, axiom, ordl(h(m(X,Y)),m(h(X),h(Y)),1)).
% a term with the variable against the constant e
cnf(c3, axiom, ordl(m(X,i(X)),e,1)).
cnf(c4, axiom, ordl(i(i(X)),X,1)).
% the same pair as c8 of o3_lpo_arity.p, here the unary s is greater
cnf(c5, axiom, ordl(s(p(X,Y)),p(s(X),s(Y)),1)).
cnf(c6, axiom, ordl(i(e),e,1)).
cnf(c7, axiom, ordl(m(X,Y),i(Z),3)).
cnf(x1, axiom, ctx(m(Y,e),Y)).
cnf(x2, axiom, ctx(i(Y),Y)).
