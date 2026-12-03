% flatten_goal 2 with SInE ("sine":1): the folded goal clause $gf1 != $gf2 and
% the definitions are in the clause list of the run only; SInE must see that
% list, or it drops them (no sine value). Several axioms do not share a symbol
% with the goal. Unsatisfiable: f(X,b) = h(X).
cnf(a1, axiom, f(X,b) = h(X)).
cnf(u1, axiom, p1(c1) = q1(c1)).
cnf(u2, axiom, p2(c2) = q2(c2)).
cnf(u3, axiom, p3(c3) = q3(c3)).
cnf(u4, axiom, p4(c4) = q4(c4)).
cnf(u5, axiom, p5(c5) = q5(c5)).
cnf(u6, axiom, p6(c6) = q6(c6)).
cnf(u7, axiom, p7(X,c7) = q7(X)).
cnf(u8, axiom, p8(X,c8) = q8(X)).
cnf(goal, negated_conjecture, f(g(a),b) != h(g(a))).
