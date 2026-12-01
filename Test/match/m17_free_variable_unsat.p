% A variable in no trigger term: in the clause X = a | X = b the variable is only
% in equations, so no trigger covers it and the matching gives the clause no
% instance. With ground_trig_free 1 it takes the constants of the list, and the
% instance for c meets a != c and b != c. Unsatisfiable.
cnf(a,axiom,X = a | X = b).
cnf(b,axiom,a != c).
cnf(c,axiom,b != c).
cnf(d,axiom,p(c)).
