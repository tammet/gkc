% A satisfiable control: no mode may report a proof; gkc reports no
% satisfiable status for a first-order search that ends without a proof.
cnf(c1,axiom,p(a)).
cnf(c2,axiom,~p(b)).
cnf(c3,axiom,(q(X) | ~p(X))).
cnf(c4,axiom,(~q(X) | r(X) | s(X))).
