% Unit equality with equations that look like commutativity but are not f(X,Y)=f(Y,X): two different symbols, the
% same variable twice, a ground instance, and an equation of three arguments. The count of commutativity axioms is 0.
% Has a proof: the goal is an instance of the first equation.
cnf(two_symbols, axiom, f(X,Y) = g(Y,X)).
cnf(same_var, axiom, f(X,X) = f(X,X)).
cnf(ground, axiom, f(a,b) = f(b,a)).
cnf(three, axiom, h(X,Y,Z) = h(Y,X,Z)).
cnf(goal, negated_conjecture, f(c,d) != g(d,c)).
