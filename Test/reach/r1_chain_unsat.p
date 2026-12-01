% Grounding over reachable atoms: a chain of states c0 -> ... -> c9. The goal
% needs p(c9) from p(c0). A clause of five variables over the eleven constants
% has 161,051 tuples in the full grounding, but its condition q is never
% reachable, so it gets no instance. ground_match 3 makes no instance (the
% conclusion p(Y) occurs nowhere negated with a ground atom); ground_match 7
% follows the chain and finds the refutation.
cnf(start,axiom,p(c0)).
cnf(step,axiom,~p(X) | ~succ(X,Y) | p(Y)).
cnf(s0,axiom,succ(c0,c1)).
cnf(s1,axiom,succ(c1,c2)).
cnf(s2,axiom,succ(c2,c3)).
cnf(s3,axiom,succ(c3,c4)).
cnf(s4,axiom,succ(c4,c5)).
cnf(s5,axiom,succ(c5,c6)).
cnf(s6,axiom,succ(c6,c7)).
cnf(s7,axiom,succ(c7,c8)).
cnf(s8,axiom,succ(c8,c9)).
cnf(big,axiom,~q(A,B,C,D,E) | r(A,B,C,D,E) | r(E,D,C,B,A)).
cnf(other,axiom,q(z,z,z,z,z) | ~r(z,z,z,z,z)).
cnf(goal,negated_conjecture,~p(c9)).
