% Own test of a completeness defect of back_demod: f(f(a))=g(d) is picked
% first; f(f(a))=b is simplified at its pick into g(d)=b, so its kept record
% f(f(a))=b stays in the unit tables. g(d)=b rewrites the active f(f(a))=g(d)
% into f(f(a))=b, which that old kept record must not subsume: the proof
% needs f(f(a))=b active. Run with "weight_select_ratio":0.
cnf(c1, axiom, f(f(a))=g(d)).
cnf(c2, axiom, f(f(a))=b).
cnf(c3, negated_conjecture, h(h(h(f(f(a)))))!=h(h(h(g(d))))).
