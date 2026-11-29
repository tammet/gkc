% The key ground_split on a derived clause (a short search: -strategytext negative_pref, 0.5 s).
% The input clauses have two variables each and are not split. The search resolves them to
% q(f(f(U)),Y) | r(U,V), three variables (p(f(f(U))) is the harder literal of a2, so it is the one
% resolved upon); when it is kept, its grounding splits it over {U}:
% S(U) | q(f(f(U)),Y) and ~S(U) | r(U,V) (or the other way round), so stat_ground_splits is at least 1
% with the key and 0 without it. The passive instances are 8 both ways (ground_inst_lk 2: 2^3 = 8
% without the split; with it the two pieces have two variables each, 2 x 2 + 2 x 2 = 8).
fof(h1, hypothesis, h(a)).
fof(h2, hypothesis, h(b)).
fof(a1, axiom, ![X,Y]: (~p(X) | q(X,Y))).
fof(a2, axiom, ![U,V]: (p(f(f(U))) | r(U,V))).
fof(c, conjecture, ?[X]: (q(X,X) & r(X,X) & s(X))).
