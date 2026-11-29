% Inst-Gen with the equality axioms (cnf_eq_axioms 1, instgen 3): a = b gives
% p(f(a)) -> p(f(b)) only through the congruence of f and of p; equality is a
% predicate in the run (no paramodulation).
fof(a1,axiom,a = b).
fof(a2,axiom,p(f(a))).
fof(a3,conjecture,p(f(b))).
