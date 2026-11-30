% The deadline inside a round of matching (ground_match 5 with ground_cc). The rule
% p(X) => p(g(X,X)) doubles the size of the term in each round; the walks over
% the terms of the new atoms (the table of the matching, the term ids of the
% closure) take twice as long in each round. The check with 500 ms must stop
% near its deadline. Satisfiable (no proof).
fof(a1,axiom,p(a)).
fof(a2,axiom,![X]: (p(X) => p(g(X,X)))).
fof(a3,axiom,~q(a)).
