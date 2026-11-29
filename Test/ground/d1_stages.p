% The key ground_stages: the instances by stages of the largest index of the tuple. The list of
% constants is [c, b, a] (the hypotheses; on a tie the order of the clause list). The clause
% q(X,Y) | r(X,Y) gets stage 0: (c,c); stage 1: (c,b), (b,c), (b,b); stage 2: (c,a), (b,a),
% (a,c), (a,b), (a,a): 9 instances. With the 3 ground hypotheses: 12 ground clauses, satisfiable.
% Without the key: 3 + 1 = 4. With ground_sat_clauses 7 the grounding stops at 7 ground clauses.
fof(h1, hypothesis, h(a)).
fof(h2, hypothesis, h(b)).
fof(h3, hypothesis, h(c)).
fof(a1, axiom, ![X,Y]: (q(X,Y) | r(X,Y))).
