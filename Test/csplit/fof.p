% clause_split: a first-order formula whose clause has two parts.
fof(a1,axiom,(! [X] : p(X)) | (! [Y] : (q(Y) & r(Y)))).
fof(a2,axiom,~p(a)).
fof(c,conjecture,r(b)).
