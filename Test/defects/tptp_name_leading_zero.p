% A name of digits with a leading zero is no TPTP integer: the proof prints '007' in
% quotes. The one-digit name 0 is an integer and prints as 0.
fof('007',axiom,p(c)).
fof(0,conjecture,p(c)).
