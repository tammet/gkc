% p counts twice: once in the goal and once in the three-clause formula.
fof(group,axiom,((p | q) & (p | r) & (p | s))).
cnf(goal,negated_conjecture,~p).
