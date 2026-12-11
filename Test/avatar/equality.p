cnf(a,axiom,(a=b | q(a))).
cnf(b,axiom,(b!=a | q(a))).
cnf(c,axiom,(a=b | ~q(a))).
cnf(d,axiom,(b!=a | ~q(a))).
