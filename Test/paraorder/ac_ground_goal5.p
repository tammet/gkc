% Commutativity and associativity of m with a ground goal of five constants
% whose two sides are compound terms: paramodulation into the goal with
% para_into_ordered 2 and 3.
cnf(commutativity, axiom, m(X,Y) = m(Y,X)).
cnf(associativity, axiom, m(m(X,Y),Z) = m(X,m(Y,Z))).
cnf(goal, negated_conjecture, m(a,m(b,m(c,m(d,e)))) != m(e,m(d,m(c,m(b,a))))).
