% LPO with term_precedence unary_first orients f(X) = g(X,X) from left to right: every rewrite
% step doubles the term. The rewriting of p(f^24(a)) stops at the word cap of LPO; no proof.
cnf(dup, axiom, f(X) = g(X,X)).
cnf(deep, axiom, p(f(f(f(f(f(f(f(f(f(f(f(f(f(f(f(f(f(f(f(f(f(f(f(f(a)))))))))))))))))))))))))).
cnf(goal, negated_conjecture, ~p(b)).
