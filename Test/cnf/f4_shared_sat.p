% Shared subformula, satisfiable variant: e(k) does not follow.
fof(a1, axiom, ![X]: (a(X) => ((b(X) & c(X)) | (d(X) & e(X))))).
fof(a2, axiom, ![Y]: (f(Y) => ((b(Y) & c(Y)) | (g(Y) & h(Y))))).
fof(a3, axiom, a(k) & ~d(k)).
fof(c, conjecture, e(k)).
