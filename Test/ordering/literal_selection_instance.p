% Before substitution neither p(f(X)) nor p(Y) dominates the other.
% After Y=a, the matched positive literal p(a) is smaller.
cnf(c,axiom,(p(f(X)) | p(Y))).
cnf(n,axiom,~p(a)).
