% conj_sym_weight: -r(X) | s(g(g(X))) has no query symbol but r, -r(X) |
% q(f(f(f(X)))) has the query symbols q and f. Without the key the first
% weighs less (four symbols against five) and is given first; with
% conj_sym_weight 20 the query symbols weigh 5 in place of 10 and the second
% is given first.
fof(h1, axiom, ![X]: (r(X) => s(g(g(X))))).
fof(h2, axiom, ![X]: (r(X) => q(f(f(f(X)))))).
fof(a1, axiom, r(b)).
fof(c1, conjecture, q(f(f(f(b))))).
