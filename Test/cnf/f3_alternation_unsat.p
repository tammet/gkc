% A disjunction of four conjunctions: a plain CNF has 2^4 = 16 clauses of 4 literals;
% with one definition per conjunction (one polarity: positive) 1 + 4*2 = 9 clauses. The negated
% conjecture gives 4 units (~a1, ~a2, ~a3, ~a4).
fof(a, axiom, ((a1 & b1) | (a2 & b2) | (a3 & b3) | (a4 & b4))).
fof(c, conjecture, (a1 | a2 | a3 | a4)).
