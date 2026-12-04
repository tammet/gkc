% A test of the rewriting of a constant to a ground compound term (wr_rewrite_constant).
% u(c,h(b,b)) is kept before the rule c = h(a,a) exists; the rule h(X,X) = k(X)
% comes last. The input implies u(k(a),k(b)), not u(k(b),k(b)): no proof.
% The clauses w1 and w2 make a, b, h and k frequent and c the rarest symbol, so
% c is the greatest symbol under the precedence invfreq (and under the weights
% precedence the heaviest).
cnf(k1, axiom, u(c,h(b,b))).
cnf(r1, axiom, ~t1 | c = h(a,a)).
cnf(r2, axiom, ~t2 | ~s1 | ~s2 | ~s3 | h(X,X) = k(X)).
cnf(w1, axiom, w(a,a,a,a,b,b,b,b)).
cnf(w2, axiom, w(h(a,b),h(b,a),k(a),k(b),h(a,b),h(b,a),k(a),k(b))).
cnf(f1, axiom, t1).
cnf(f2, axiom, t2).
cnf(f3, axiom, s1).
cnf(f4, axiom, s2).
cnf(f5, axiom, s3).
cnf(g1, negated_conjecture, ~ u(k(b),k(b))).
