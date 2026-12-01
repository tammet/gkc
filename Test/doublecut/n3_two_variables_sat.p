% No double cut: in the target p(Y) | q(Z) | s the two cutter occurrences of X
% would need two different target variables.
cnf(c,axiom,~p(X) | q(X)).
cnf(t,axiom,p(Y) | q(Z) | s).
