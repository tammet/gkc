% Own test: ground joinability (strategy key ground_join). The equation u
% cannot be oriented. For X>Y the instance k(X,Y,a) rewrites to k(Y,a,X),
% and for Y>X the instance k(Y,a,X) rewrites to k(X,Y,a), so the sides of
% e1 join in both strict orders of X and Y. With X=Y the instances
% k(X,X,a) and k(X,a,X) cannot be compared (a variable against a
% constant), so e1 fails in the order with equal variables and is kept.
% The test tries that order second and stops there (2 orders).
cnf(u, axiom, k(X,Y,a) = k(Y,a,X)).
cnf(e1, axiom, h(k(X,Y,a)) = h(k(Y,a,X))).
cnf(goal, negated_conjecture, h(b) != c).
