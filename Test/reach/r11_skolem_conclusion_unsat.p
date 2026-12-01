% Grounding over reachable atoms with a Skolem function in a conclusion: every
% p has a q-successor sk(X). The atoms q(a,sk(a)) and r(sk(a)) have depth 1,
% so ground_reach_depth 1 reaches the goal.
cnf(a,axiom,p(a)).
cnf(b,axiom,~p(X) | q(X,sk(X))).
cnf(c,axiom,~q(X,Y) | r(Y)).
cnf(goal,negated_conjecture,~r(sk(a))).
