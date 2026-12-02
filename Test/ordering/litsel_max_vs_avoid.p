% Maximality against predicate avoidance: the maximal literals of c1 are
% ~p(f(f(X))) and s(g(g(Y))) (incomparable). unique_max_or_complex selects
% the maximal negative ~p(f(f(X))) although p occurs positively;
% avoid_positive_predicate selects ~r(X), whose predicate has no positive
% occurrence.
cnf(c1,axiom,(~p(f(f(X))) | ~r(X) | p(Y) | s(g(g(Y))))).
cnf(c2,axiom,p(f(f(a)))).
cnf(c3,axiom,r(a)).
cnf(c4,negated_conjecture,~p(b)).
cnf(c5,negated_conjecture,~s(g(g(b)))).
