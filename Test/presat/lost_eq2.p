% Test/presat: as lost_eq1.p, with the larger sides f(X,X) and f(Y,Y) on
% both sides of the equations: one of them keeps f(X,X) (a1 here), and the
% problem is proved
cnf(a1,axiom, f(X,X) = a).
cnf(a2,axiom, b = f(Y,Y)).
cnf(a3,axiom, r(f(c,Z)) | ~ q(Z)).
cnf(a4,axiom, q(c)).
cnf(g1,negated_conjecture, ~ r(a)).
