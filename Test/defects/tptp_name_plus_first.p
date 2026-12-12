% The name +4 as the first formula keeps its name; the names -a and -b (no TPTP
% names) get two different names $invalid_name_N.
fof(+4,axiom,p(c)).
fof(-a,axiom,r(c)).
fof(-b,axiom,s(c)).
fof(g,conjecture,(p(c)&r(c)&s(c))).
