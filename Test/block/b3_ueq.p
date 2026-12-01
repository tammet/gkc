% UEQ: the block (no second place) has the cvc5-style check from the
% ground clauses, then trigger matching modulo the closure from one instance of
% every clause, both with 1000 instances per clause and round. Unsatisfiable.
cnf(a,axiom,f(X,e) = X).
cnf(b,axiom,f(e,X) = X).
cnf(g,negated_conjecture,f(a,f(e,e)) != a).
