% A subformula of one polarity only: (q(X) & r(X)) occurs only positively, so its definition needs
% one direction: ~df(X) | q(X), ~df(X) | r(X).
fof(a1, axiom, ![X]: (p(X) => ((q(X) & r(X)) | (s(X) & t(X)) | (u(X) & v(X))))).
fof(a2, axiom, p(a) & ~s(a) & ~u(a)).
fof(c, conjecture, r(a)).
