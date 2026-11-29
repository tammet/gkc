% Matching rounds (ground_match): the instance needs the ground compound term
% f(a) of the input; the list of constants has only a, so the budget over the
% list gives ~p(a) | q(a), and a match of ~p(X) against p(f(a)) gives X := f(a).
fof(a1,axiom,p(f(a))).
fof(a2,axiom,![X]:(~p(X) | q(X))).
fof(a3,axiom,~q(f(a))).
