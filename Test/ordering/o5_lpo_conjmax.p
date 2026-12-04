% The self test of the precedence "invfreqconjmax": the symbols of goal and
% assumption clauses are greater than the others; in each part fewer
% occurrences is greater. k occurs more often than f, but only k is in the
% negated conjecture, so k > f. Under "invfreq" f > k.
% ordl(A,B,R): the result R for A against B under LPO (1 A greater, 2 B greater, 3 neither).
cnf(t1, axiom, term(k(a))).
cnf(t2, axiom, term(k(b))).
cnf(t3, axiom, term(k(k(a)))).
cnf(t4, axiom, term(f(a))).
cnf(g1, negated_conjecture, ~ goalp(k(a))).
% k > f: k(a) > f(a) > a, so k(a) > f(f(a))
cnf(c1, axiom, ordl(k(a),f(f(a)),1)).
cnf(c2, axiom, ordl(k(X),f(X),1)).
