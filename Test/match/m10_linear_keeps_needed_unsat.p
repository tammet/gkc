% ground_match 6, the linear rule must not lose the needed instance: as m9, but the
% instance needs X = a1 and the clause has the literal t(X) with ~t(a1) only. The
% first match of the round takes a0 and uses q(b,c7) and r(c7,d); the match with a1 comes
% when a later round finds the a0 instance a repeat (a repeat uses no term).
fof(p0,axiom,p(a0,b)).
fof(p1,axiom,p(a1,b)).
fof(q0,axiom,q(b,c0)).
fof(q1,axiom,q(b,c1)).
fof(q2,axiom,q(b,c2)).
fof(q3,axiom,q(b,c3)).
fof(q4,axiom,q(b,c4)).
fof(q5,axiom,q(b,c5)).
fof(q6,axiom,q(b,c6)).
fof(q7,axiom,q(b,c7)).
fof(q8,axiom,q(b,c8)).
fof(q9,axiom,q(b,c9)).
fof(r7,axiom,r(c7,d)).
fof(rule,axiom,![X,Y,Z,W]: (~p(X,Y) | ~q(Y,Z) | ~r(Z,W) | t(X))).
fof(goal,axiom,~t(a1)).
