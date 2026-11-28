% Nested equivalences: p <=> (q <=> (r <=> s)). A plain CNF of an equivalence chain of 4 atoms has
% 8 clauses of 4 literals. The negated conjecture adds 4 unit clauses: 12 clauses.
fof(a, axiom, (p <=> (q <=> (r <=> s)))).
fof(c, conjecture, ((p & q & r) => s)).
