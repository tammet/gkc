% FEQ with function symbols: the block has the cvc5-style check with 64 and
% with 1000 instances per clause and round, then the same check with the wider
% trigger rules, then with 64 and the clause list read from its end; the
% second place has the check with 64 and 25 s. Theorem.
fof(a,axiom,![X]: f(X) = g(X)).
fof(b,axiom,p(f(c))).
fof(g,conjecture,p(g(c))).
