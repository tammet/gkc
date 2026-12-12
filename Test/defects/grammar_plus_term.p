fof(a,axiom,p(+5)).
fof(g,conjecture,p(5)).
% The term +5 is the integer 5 (a TPTP signed integer). The grammar read +5 with an
% empty left side and a stale value of the parser stack; gkc crashed or hung on this input.
