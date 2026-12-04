% cnf_eq_res_del and SInE: the clause irr becomes r(b), a new clause, whose
% clause id is above the ids of the input clauses (SInE stores its values by
% clause id). The regress case checks the proof of a run with "sine":1.
cnf(goal,negated_conjecture,( ~ q(a) )).
cnf(irr,axiom,( r(X) | X != b )).
cnf(ax1,axiom,( q(X) | ~ s(X) )).
cnf(ax2,axiom,( s(a) )).
cnf(ax3,axiom,( t(c) | u(c) )).
