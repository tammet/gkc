% The self test of LPO (strategy key term_ordering "lpo") with the precedence
% "arity": a higher arity is greater; at the same arity fewer occurrences is
% greater. Here p occurs more often than m, so m > p > s > the constants.
% ordl(A,B,R): the result R for A against B under LPO with this precedence
% (1 A greater, 2 B greater, 3 neither). The self test also compares every
% pair of terms with a separate textbook LPO, without and with bindings.
cnf(t1, axiom, term(p(p(a,a),p(a,a)))).
cnf(t2, axiom, term(p(p(b,b),p(b,b)))).
cnf(t3, axiom, term(p(X,s(Y)))).
cnf(t4, axiom, term(m(X,a))).
cnf(t5, axiom, term(s(s(X)))).
% distributivity from the left and from the right: m > p orients both
cnf(c1, axiom, ordl(m(X,p(Y,Z)),p(m(X,Y),m(X,Z)),1)).
cnf(c2, axiom, ordl(m(p(X,Y),Z),p(m(X,Z),m(Y,Z)),1)).
% associativity: the first arguments decide
cnf(c3, axiom, ordl(m(m(X,Y),Z),m(X,m(Y,Z)),1)).
% commutativity: no orientation
cnf(c4, axiom, ordl(m(X,Y),m(Y,X),3)).
% a variable and a term that contains it
cnf(c5, axiom, ordl(p(X,a),X,1)).
cnf(c6, axiom, ordl(X,p(Y,a),3)).
% a constant and a binary term
cnf(c7, axiom, ordl(a,p(b,b),2)).
% the unary s is below the binary p: the right side is greater
cnf(c8, axiom, ordl(s(p(X,Y)),p(s(X),s(Y)),2)).
% the same arity: the first different arguments decide (b occurs as often as a, later)
cnf(c9, axiom, ordl(p(a,b),p(b,a),2)).
cnf(x1, axiom, ctx(p(Y,a),Y)).
cnf(x2, axiom, ctx(s(Y),Y)).
