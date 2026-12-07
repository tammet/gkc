% The fact at depth three closes the contradiction.
cnf(goal,negated_conjecture,~p0).
cnf(a1,axiom,(p0 | ~p1)).
cnf(a2,axiom,(p1 | ~p2)).
cnf(a3,axiom,p2).
cnf(unrelated,axiom,unrelated).
