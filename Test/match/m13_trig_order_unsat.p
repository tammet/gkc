% ground_trig_order: in the clause of the rule below the literal order gives the
% multi-trigger goal(X1), r(X1,Y1), r(X2,Y2), r(X3,Y3), whose join over the 36
% facts r(f(ai),f(bj)) gives 6 x 36 x 36 matches and spends the budget of a
% round (64) before the needed one. With the key the terms with the most new
% variables come first: t(X1,X2,X3), t(Y1,Y2,Y3), with 4 matches, and the proof
% is found at once. (The clausifier puts the conjuncts of a condition in reverse
% order, so the t conditions come first in the formula.) Unsatisfiable.
fof(r00,axiom,r(f(a0),f(b0))).
fof(r01,axiom,r(f(a0),f(b1))).
fof(r02,axiom,r(f(a0),f(b2))).
fof(r03,axiom,r(f(a0),f(b3))).
fof(r04,axiom,r(f(a0),f(b4))).
fof(r05,axiom,r(f(a0),f(b5))).
fof(r10,axiom,r(f(a1),f(b0))).
fof(r11,axiom,r(f(a1),f(b1))).
fof(r12,axiom,r(f(a1),f(b2))).
fof(r13,axiom,r(f(a1),f(b3))).
fof(r14,axiom,r(f(a1),f(b4))).
fof(r15,axiom,r(f(a1),f(b5))).
fof(r20,axiom,r(f(a2),f(b0))).
fof(r21,axiom,r(f(a2),f(b1))).
fof(r22,axiom,r(f(a2),f(b2))).
fof(r23,axiom,r(f(a2),f(b3))).
fof(r24,axiom,r(f(a2),f(b4))).
fof(r25,axiom,r(f(a2),f(b5))).
fof(r30,axiom,r(f(a3),f(b0))).
fof(r31,axiom,r(f(a3),f(b1))).
fof(r32,axiom,r(f(a3),f(b2))).
fof(r33,axiom,r(f(a3),f(b3))).
fof(r34,axiom,r(f(a3),f(b4))).
fof(r35,axiom,r(f(a3),f(b5))).
fof(r40,axiom,r(f(a4),f(b0))).
fof(r41,axiom,r(f(a4),f(b1))).
fof(r42,axiom,r(f(a4),f(b2))).
fof(r43,axiom,r(f(a4),f(b3))).
fof(r44,axiom,r(f(a4),f(b4))).
fof(r45,axiom,r(f(a4),f(b5))).
fof(r50,axiom,r(f(a5),f(b0))).
fof(r51,axiom,r(f(a5),f(b1))).
fof(r52,axiom,r(f(a5),f(b2))).
fof(r53,axiom,r(f(a5),f(b3))).
fof(r54,axiom,r(f(a5),f(b4))).
fof(r55,axiom,r(f(a5),f(b5))).
fof(t1,axiom,t(f(a1),f(a2),f(a3))).
fof(t2,axiom,t(f(b1),f(b2),f(b3))).
fof(rule,axiom,![X1,X2,X3,Y1,Y2,Y3]: ((t(X1,X2,X3) & t(Y1,Y2,Y3) & r(X1,Y1) & r(X2,Y2) & r(X3,Y3)) => goal(X1))).
fof(g,axiom,~goal(f(a1))).
