% The congruence closure (ground_cc): two congruence steps: a = b gives f(a) = f(b) and then g(f(a)) = g(f(b))
fof(a1,axiom,a = b).
fof(a2,axiom,g(f(a)) != g(f(b))).
