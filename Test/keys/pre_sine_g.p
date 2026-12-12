% The input key pre_sine_g: the symbol c occurs in five formulas (a1, f1..f4).
% Each fi has a rarer symbol zi, so with the tolerance 1.5 c does not trigger
% fi: pre_sine keeps the goal and a1 (2 of 6). With pre_sine_g 5 a symbol in
% at most 5 formulas triggers all of them: 6 of 6 are kept.
cnf(goal,negated_conjecture,~p0).
cnf(a1,axiom,(p0 | ~c)).
cnf(f1,axiom,(c | z1)).
cnf(f2,axiom,(c | z2)).
cnf(f3,axiom,(c | z3)).
cnf(f4,axiom,(c | ~z4)).
