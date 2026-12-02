% single_best selects the positive equation of c1 (more symbols than p(X)),
% although the predicate literal p(X) is the maximal one. The proof uses it
% from c1 under X=b: paramodulation into q(f(g(h(b)))) gives q(a) | p(b).
cnf(c1,axiom,(f(g(h(X)))=a | p(X))).
cnf(c2,axiom,q(f(g(h(b))))).
cnf(c3,axiom,~q(a)).
cnf(c4,negated_conjecture,~p(b)).
