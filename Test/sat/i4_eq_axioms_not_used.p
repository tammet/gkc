% The equality axioms of cnf_eq_axioms are left out of a run without instgen:
% the search is the same with the key on and off.
fof(a1,axiom,![X,Y]:(f(X,Y) = f(Y,X))).
fof(a2,axiom,![X]:(g(X) = f(X,c))).
fof(a3,axiom,![X]:(p(f(X,X)) | q(g(X)))).
fof(a4,axiom,~q(f(d,c))).
fof(a5,conjecture,p(f(d,d))).
