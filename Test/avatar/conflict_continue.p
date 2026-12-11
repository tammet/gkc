% An empty clause with a support during the inferences of the picked clause
% p(k(k(k(a)))) (with the unit ~p(X) of a component) must not stop its
% resolution with ~p(Z) | t(Z), the only way to t(k(k(k(a)))).
cnf(c1,axiom,~p(X) | ~q(g(Y))).
cnf(h,axiom,~p(Z) | t(Z)).
cnf(c4,axiom,~t(Z) | q(g(Z))).
cnf(s1,axiom,s1(k(k(k(a))))).
cnf(s2,axiom,~s1(X) | s2(X)).
cnf(sp,axiom,~s2(X) | p(X)).
