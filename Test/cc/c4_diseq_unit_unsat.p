% The congruence closure (ground_cc): a disequality unit of the input (a != b) is a false equality atom; a = c and b = c put a and b into one class
fof(a1,axiom,a != b).
fof(a2,axiom,a = c).
fof(a3,axiom,b = c).
