% Satisfiable (E): leq(n2,pred(n400)), leq(n1,pred(n400)), pred(n400) != n1 and ~q(a) hold together.
% A unit-resulting resolution step must not match the nucleus literal leq(n1,X) with the derived
% equality unit pred(n400) != n1 in the swapped orientation (the predicate symbols differ).
cnf(c9,axiom,(~leq(n2,X) | leq(n1,X))).
cnf(u42,axiom,(leq(n2,pred(n400)))).
cnf(r11,axiom,(q(a) | pred(n400) != n1)).
cnf(nq,axiom,(~q(a))).
