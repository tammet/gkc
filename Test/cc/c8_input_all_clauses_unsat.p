% The check of the input clauses grounds every input clause: with a unit
% strategy (res_arglen_limit 1) the loading of the run leaves out the non-unit
% clause a = b | p; with ground_sat_input_ms the check grounds it, and with ~p and
% the closure the set is refuted.
fof(a1,axiom,(a = b | p)).
fof(a2,axiom,~p).
fof(a3,axiom,f(a) != f(b)).
