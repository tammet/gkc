% The TPTP proof print: the formula of a stored skolemized step (<name>_$sk)
% has free variables; a fof line must be closed, so it prints under a universal
% quantifier: ! [X1] : (...). Theorem.
fof(a,axiom,![X]: (q(X) => r(X))).
fof(b,axiom,q(c)).
fof(g,conjecture,r(c)).
