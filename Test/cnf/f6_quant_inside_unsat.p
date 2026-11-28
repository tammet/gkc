% A quantifier inside a subformula that can be renamed: the definition of ![Y]: (q(X,Y) & r(Y))
% has the free variable X only.
fof(a1, axiom, ![X]: (p(X) | (![Y]: (q(X,Y) & r(Y))) | (s(X) & t(X)))).
fof(a2, axiom, ~p(a) & ~s(a)).
fof(c, conjecture, ![Z]: q(a,Z)).
