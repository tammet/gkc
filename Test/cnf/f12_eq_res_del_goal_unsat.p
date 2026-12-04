% cnf_eq_res_del on a goal clause: ~p(X) | X != a becomes ~p(a), a goal clause
% with the role of its input clause. The analysis counts it as a goal clause
% (in_goal_count 1), also with the default cnf_eq_res_del 1.
cnf(goal,negated_conjecture,( ~ p(X) | X != a )).
cnf(ax1,axiom,( p(a) | q(b) )).
cnf(ax2,axiom,( ~ q(b) )).
