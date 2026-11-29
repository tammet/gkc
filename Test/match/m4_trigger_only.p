% Matching rounds, the trigger form (ground_match 4): no literal of the clause
% ~p(X) | q(g(X)) meets an atom of the other sign, but its trigger g(X) matches
% the ground term g(h(a)) of the atom s(g(h(a))): the instance with X := h(a).
fof(a1,axiom,s(g(h(a)))).
fof(a2,axiom,![X]:(~p(X) | q(g(X)))).
fof(a3,axiom,~t(b)).
