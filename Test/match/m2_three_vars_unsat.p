% Matching rounds: a clause of three variables; matching ~s(X,Y,Z) against the
% one ground atom s(c3,c17,c19) gives the needed tuple at once, while the
% budget over the list of 20 constants would need many tuples.
fof(r1,axiom,r(c1)).
fof(r2,axiom,r(c2)).
fof(r3,axiom,r(c3)).
fof(r4,axiom,r(c4)).
fof(r5,axiom,r(c5)).
fof(r6,axiom,r(c6)).
fof(r7,axiom,r(c7)).
fof(r8,axiom,r(c8)).
fof(r9,axiom,r(c9)).
fof(r10,axiom,r(c10)).
fof(r11,axiom,r(c11)).
fof(r12,axiom,r(c12)).
fof(r13,axiom,r(c13)).
fof(r14,axiom,r(c14)).
fof(r15,axiom,r(c15)).
fof(r16,axiom,r(c16)).
fof(r17,axiom,r(c17)).
fof(r18,axiom,r(c18)).
fof(r19,axiom,r(c19)).
fof(r20,axiom,r(c20)).
fof(a1,axiom,s(c3,c17,c19)).
fof(a2,axiom,![X,Y,Z]:(~s(X,Y,Z) | t(X,Y,Z))).
fof(a3,axiom,~t(c3,c17,c19)).
