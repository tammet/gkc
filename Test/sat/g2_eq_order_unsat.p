% The ground step: a = b and b = a are one propositional variable, so
% {a = b, p}, {b != a, p} and {~p} are unsatisfiable.
fof(a1, axiom, (a = b | p)).
fof(a2, axiom, (b != a | p)).
fof(c, conjecture, p).
