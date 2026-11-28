% One polarity, satisfiable variant: t(a) does not follow.
fof(a1, axiom, ![X]: (p(X) => ((q(X) & r(X)) | (s(X) & t(X)) | (u(X) & v(X))))).
fof(a2, axiom, p(a) & ~s(a) & ~u(a)).
fof(c, conjecture, t(a)).
