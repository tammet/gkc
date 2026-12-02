% fewest_inferences without equality. The six units are picked first and
% stay active; c7 is picked last. Counts at the activation of c7:
%   ~p(f(X)): p(f(a)), p(f(b)) unify; p(g(c)) is in the bucket of p and does
%             not unify: 2
%   s(Y,Y):   ~s(c,c) unifies, ~s(a,b) does not (repeated variable): 1
%   t(Z):     ~t(a): 1
% s(Y,Y) and t(Z) tie at 1; t(Z) has fewer variables at the top level and is
% selected.
cnf(c1,axiom,p(f(a))).
cnf(c2,axiom,p(f(b))).
cnf(c3,axiom,p(g(c))).
cnf(c4,axiom,~s(a,b)).
cnf(c5,axiom,~s(c,c)).
cnf(c6,axiom,~t(a)).
cnf(c7,axiom,(~p(f(X)) | s(Y,Y) | t(Z))).
