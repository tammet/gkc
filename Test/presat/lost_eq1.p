% Test/presat: presat 2 with two unit equations whose larger sides
% s(s(s(X))) are variants. Each would rewrite the other to h(k,X) = h(X,k),
% and no equation with s(s(s(X))) would stay. A changed clause rewrites
% nothing in its round, so one of them keeps s(s(s(X))) (a1 here) and the
% problem is proved
cnf(a1,axiom, h(X,k) = s(s(s(X)))).
cnf(a2,axiom, h(k,X) = s(s(s(X)))).
cnf(a3,axiom, t(s(Y)) | ~ u(Y)).
cnf(a4,axiom, u(s(s(c)))).
cnf(g1,negated_conjecture, ~ t(h(c,k))).
