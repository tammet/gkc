% Test/presat: presat 2 with three unit equations of the larger side s(s(X)):
% two of them become equations of a, b and c, and one keeps s(s(X)) (a1
% here); the problem is proved
cnf(a1,axiom, s(s(X)) = a).
cnf(a2,axiom, s(s(X)) = b).
cnf(a3,axiom, s(s(X)) = c).
cnf(a4,axiom, t(s(Y)) | ~ u(Y)).
cnf(a5,axiom, u(s(d))).
cnf(g1,negated_conjecture, ~ t(a)).
