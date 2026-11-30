% The list of constants without propositional atoms (the first version of the
% test g1). The atom g occurs four times, but it is no argument of a predicate or
% a function, so the list is c1, c2 (c1 first: four occurrences). The clause
% ~p(X,Y) | g gets at most 3 instances (ground_inst_cap 3, l1 = l2 = 2): (c1,c1),
% (c2,c1), (c2,c2); the last with p(c2,c2) and ~g gives the proof. When g was a
% constant of the list (c1, g, c2), the limit 2 gave only c1 and g, and no proof.
fof(a1,axiom,p(c2,c2)).
fof(a2,axiom,s(c1)).
fof(a3,axiom,t(c1)).
fof(a4,axiom,u(c1)).
fof(a5,axiom,v(c1)).
fof(a6,axiom,![X,Y]: (~p(X,Y) | g)).
fof(a7,axiom,~g).
