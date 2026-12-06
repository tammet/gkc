% Own test: back_demod turns the negated goal f(a)!=f(b) into f(b)!=f(b) or
% f(a)!=f(a): a proof at the rewriting. a=b is derived late (from c2, c3).
cnf(c1, negated_conjecture, f(a)!=f(b)).
cnf(c2, axiom, q(z1,z2,z3) | a=b).
cnf(c3, axiom, ~q(z1,z2,z3)).
