% cnf_eq_res_del and SInE: the clause irr becomes r(b), a new clause. Its clause
% id must differ from the ids of the input clauses: SInE stores its values by
% clause id, so a new clause with the id of the goal clause takes the SInE
% value of the goal and is kept in a run with "sine":1, though it shares no
% symbol with the goal.
cnf(goal,negated_conjecture,( ~ q(a) )).
cnf(irr,axiom,( r(X) | X != b )).
cnf(ax1,axiom,( q(X) | ~ s(X) )).
cnf(ax2,axiom,( s(a) )).
cnf(ax3,axiom,( t(c) | u(c) )).
