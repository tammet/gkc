% Own test: ground joinability (strategy key ground_join). The equation e1
% has five variables and long sides that are equal modulo AC. Each order of
% the variables needs many rewrite steps, so the test reaches the step
% budget (10000 steps over all orders) and e1 is kept.
cnf(assoc, axiom, f(f(X,Y),Z) = f(X,f(Y,Z))).
cnf(comm, axiom, f(X,Y) = f(Y,X)).
cnf(lcomm, axiom, f(X,f(Y,Z)) = f(Y,f(X,Z))).
cnf(e1, axiom, f(X1,f(X2,f(X3,f(X4,f(X5,f(X1,f(X2,f(X3,f(X4,f(X5,f(X1,f(X2,f(X3,f(X4,X5)))))))))))))) = f(X5,f(X4,f(X3,f(X2,f(X1,f(X5,f(X4,f(X3,f(X2,f(X1,f(X4,f(X3,f(X2,f(X1,X5))))))))))))))).
cnf(goal, negated_conjecture, f(a,b) != c).
