% Own test, the three ground clauses of the same defect with constants: in
% this build b is above c in the precedence, so c=b is oriented b>c and the
% rewriting does not apply; the run must find the proof.
cnf(c1, axiom, f(a)=b).
cnf(c2, axiom, f(a)=c).
cnf(c3, negated_conjecture, h(h(h(f(a))))!=h(h(h(c)))).
