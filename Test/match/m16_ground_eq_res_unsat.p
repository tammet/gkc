% ground_eq_res: the check reads the clause after equality resolution with
% deletion. The clause ~p(X) | Y != X | q(X) of the rule has the variable Y only
% in the equation, so no trigger covers it and the matching makes no instance
% (with ground_seed_ground_only 1 no instance by the list either). With the key
% the check reads ~p(X) | q(X), and the proof is found; the search keeps the
% original clause. Unsatisfiable.
fof(a1,axiom,p(f(a))).
fof(a2,axiom,~q(f(a))).
fof(r,axiom,![X,Y]: ((p(X) & Y = X) => q(X))).
