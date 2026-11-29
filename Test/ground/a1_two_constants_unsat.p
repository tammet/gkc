% Several instances per clause (the keys ground_inst_l1, ground_inst_l2): the refutation needs the instance of the second axiom with X := a,
% Y := b. The list of constants is [a, b] (a and b occur twice each, a first; b is a constant of
% the question). With one constant (a) the ground instances are p(a,b), ~p(a,a) | q(a,a), ~q(b,a):
% satisfiable. With ground_inst_l1 2 and ground_inst_l2 2 the instances of the second axiom are, by
% stages, (a,a); (a,b), (b,a), (b,b); the instance ~p(a,b) | q(b,a) gives the refutation.
fof(a1, axiom, p(a,b)).
fof(a2, axiom, ![X,Y]: (~p(X,Y) | q(Y,X))).
fof(c, conjecture, q(b,a)).
