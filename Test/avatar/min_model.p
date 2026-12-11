% avatar_min_model: the splits give the SAT clauses (P | Q) and (P | S); a
% model with P true needs neither Q nor S.
cnf(c1,axiom,p(X) | q(Y)).
cnf(c2,axiom,p(X) | s(Y)).
cnf(c3,axiom,~p(a) | ~p(b)).
cnf(c4,axiom,~q(c) | ~s(d)).
cnf(c5,axiom,~p(e) | q(f) | s(g)).
