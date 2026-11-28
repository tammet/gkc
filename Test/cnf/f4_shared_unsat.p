% A subformula that occurs twice, up to the name of the variable: (b(X) & c(X)). Sharing gives one
% definition for both occurrences.
fof(a1, axiom, ![X]: (a(X) => ((b(X) & c(X)) | (d(X) & e(X))))).
fof(a2, axiom, ![Y]: (f(Y) => ((b(Y) & c(Y)) | (g(Y) & h(Y))))).
fof(a3, axiom, a(k) & ~d(k)).
fof(c, conjecture, c(k)).
