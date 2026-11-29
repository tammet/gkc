% Matching rounds: no literal of the clause ~p(X) | q(X) meets an atom of the
% other sign (p occurs only negatively, q only positively): no instance by
% matching.
fof(a1,axiom,~p(a)).
fof(a2,axiom,q(b)).
fof(a3,axiom,![X]:(~p(X) | q(X))).
fof(a4,axiom,r(f(c))).
