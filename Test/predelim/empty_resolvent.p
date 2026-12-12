% cnf_pred_elim: 10 predicates p1..p10 can be eliminated; the predicate big cannot (big(a) and ~big(a) give an empty resolvent, left to the search).
% Before the fix the rejection of big ended the round, and fewer were eliminated.
cnf(c1a,axiom,r1(X) | p1(X)).
cnf(c1b,axiom,~p1(X) | s1(X)).
cnf(c2a,axiom,r2(X) | p2(X)).
cnf(c2b,axiom,~p2(X) | s2(X)).
cnf(c3a,axiom,r3(X) | p3(X)).
cnf(c3b,axiom,~p3(X) | s3(X)).
cnf(c4a,axiom,r4(X) | p4(X)).
cnf(c4b,axiom,~p4(X) | s4(X)).
cnf(c5a,axiom,r5(X) | p5(X)).
cnf(c5b,axiom,~p5(X) | s5(X)).
cnf(c6a,axiom,r6(X) | p6(X)).
cnf(c6b,axiom,~p6(X) | s6(X)).
cnf(c7a,axiom,r7(X) | p7(X)).
cnf(c7b,axiom,~p7(X) | s7(X)).
cnf(c8a,axiom,r8(X) | p8(X)).
cnf(c8b,axiom,~p8(X) | s8(X)).
cnf(c9a,axiom,r9(X) | p9(X)).
cnf(c9b,axiom,~p9(X) | s9(X)).
cnf(c10a,axiom,r10(X) | p10(X)).
cnf(c10b,axiom,~p10(X) | s10(X)).
cnf(ea,axiom,big(a)).
cnf(eb,axiom,~big(a)).
cnf(sym,axiom,~e(X,Y) | e(Y,X)).
cnf(e1,axiom,e(a,b)).
cnf(goal,negated_conjecture,~e(b,a)).
