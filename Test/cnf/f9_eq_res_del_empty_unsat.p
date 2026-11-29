% Equality resolution with deletion: the clause X != c would become empty. It stays an input
% clause (one literal), and the search refutes it at once (c != c). The axioms are contradictory.
fof(a1, axiom, ![X]: X != c).
fof(a2, axiom, p(d)).
