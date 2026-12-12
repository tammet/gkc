fof(a,axiom,p(c)).
fof(+5,axiom,q(c)).
fof(g,conjecture,(p(c)&q(c))).
% The name +5 after another formula: the parser reads it with a stale left side
% (gkc crashed on this valid TPTP input). The proof keeps the name +5.
% This comment stays at the end: a comment before the formulas changes the stale value.
