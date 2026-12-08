cnf(satellite, axiom, p(X,f(X))).
cnf(nucleus, axiom, (~p(a,X) | ~p(b,Y) | r(X,Y))).
cnf(goal, negated_conjecture, ~r(f(a),f(c))).
