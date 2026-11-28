% Nested equivalences, satisfiable variant: p => s does not follow (p, ~q, ~r, ~s is a model).
% Plain CNF: 8 axiom clauses and 2 units: 10 clauses.
fof(a, axiom, (p <=> (q <=> (r <=> s)))).
fof(c, conjecture, (p => s)).
