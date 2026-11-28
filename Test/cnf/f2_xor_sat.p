% Exclusive or, satisfiable variant: p <=> q does not follow (p, ~q, r is a model).
% Plain CNF: 4 axiom clauses, 2 clauses of the negated conjecture: 6 clauses.
fof(a, axiom, ((p <~> q) & (q <~> r))).
fof(c, conjecture, (p <=> q)).
