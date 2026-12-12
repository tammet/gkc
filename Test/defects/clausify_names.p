% Input names in the -clausify -tptp output: a name that is not a plain lower-case
% word keeps its quotes; 12 is an integer name.
cnf('Abc',axiom,p(c)).
cnf('_x',axiom,q(c)).
cnf('007',axiom,r(c)).
cnf(ok_1,axiom,s(c)).
cnf(12,axiom,t(c)).
