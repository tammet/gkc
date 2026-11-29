% The key ground_split: non-ground splitting before grounding (here with ground_stages and the
% order freq_question_assumption_rest, so that all constants a, b, c are in the list). The clause
% ~p(X,Y) | ~q(Y,Z) | r(Z,W) has four variables. Split over {Z}: C1 = r(Z,W) (the part with the
% fewest variables), C2 = ~p(X,Y) | ~q(Y,Z): $gs1(Z) | r(Z,W) and ~$gs1(Z) | ~p(X,Y) | ~q(Y,Z).
% The second, three variables, splits over {Y}: $gs2(Y) | ~$gs1(Z) | ~q(Y,Z) and ~$gs2(Y) | ~p(X,Y).
% The ground instances (Z,W) := (c,a), (Y,Z) := (b,c), (X,Y) := (a,b) with p(a,b), q(b,c),
% ~r(c,a) are unsatisfiable. In the TPTP proof each $gs predicate has its definition
% $gsK(V) <=> ![W]: C2, and the pieces are steps from the clause and the definition.
fof(a1, axiom, p(a,b)).
fof(a2, axiom, q(b,c)).
fof(a3, axiom, ![X,Y,Z,W]: (~p(X,Y) | ~q(Y,Z) | r(Z,W))).
fof(c, conjecture, r(c,a)).
