% A unique maximal positive alongside a negative: in ~q(X) | p(f(f(X))) the
% positive literal is the only maximal one, so unique_max_or_complex keeps
% it; avoid_positive_predicate selects the negative ~q(X).
cnf(c1,axiom,(~q(X) | p(f(f(X))))).
cnf(c2,axiom,q(a)).
cnf(c3,negated_conjecture,~p(f(f(a)))).
