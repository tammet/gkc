% Triggers modulo the classes (ground_match 5): a unit equation instantiated
% from the terms of the goal: commutativity of f, and the goal
% f(f(a,b),c) = f(c,f(b,a)), which needs two instances and a congruence step.
fof(a1,axiom,![X,Y]: f(X,Y) = f(Y,X)).
fof(goal,conjecture,f(f(a,b),c) = f(c,f(b,a))).
