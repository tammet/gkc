% Commutativity and associativity of m with a ground goal of two compound
% sides: with para_into_ordered 3 steps into the smaller side of the goal are
% made that the test of the "into" literal of value 2 leaves out
% (stat_para_lit_exempt_new).
cnf(commutativity, axiom, m(X,Y) = m(Y,X)).
cnf(associativity, axiom, m(m(X,Y),Z) = m(X,m(Y,Z))).
cnf(goal, negated_conjecture, m(b,m(a,m(d,c))) != m(m(c,d),m(a,b))).
