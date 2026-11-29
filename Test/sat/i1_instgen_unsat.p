% Inst-Gen (instgen 2): the instances p(b,a) | q(b) and ~p(b,a) | r(a) of the pair p(X,a), ~p(b,Y) with ~q(b), ~r(a)
fof(a1,axiom,![X]:(p(X,a) | q(X))).
fof(a2,axiom,![Y]:(~p(b,Y) | r(Y))).
fof(a3,axiom,~q(b)).
fof(a4,axiom,~r(a)).
