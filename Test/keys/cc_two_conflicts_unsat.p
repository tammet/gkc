% The key ground_cc_conflicts: two independent congruence conflicts in one model.
% With ground_cc_conflicts 1 one closure adds one conflict clause; with 2 or more
% it adds both (stat_ground_cc_conflicts 1 or 2).
fof(a1,axiom,a = b).
fof(a2,axiom,f(a) != f(b)).
fof(a3,axiom,c = d).
fof(a4,axiom,g(c) != g(d)).
