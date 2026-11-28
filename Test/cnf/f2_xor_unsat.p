% Exclusive or: (p <~> q) & (q <~> r) gives p <=> ~q, q <=> ~r. Plain CNF: 4 clauses of 2 literals;
% the negated conjecture ~(p <=> r) gives 2 clauses: 6 clauses.
fof(a, axiom, ((p <~> q) & (q <~> r))).
fof(c, conjecture, (p <=> r)).
