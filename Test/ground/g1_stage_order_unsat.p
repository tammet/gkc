% The order of the tuples inside a stage (worked out by hand). The list of
% constants by frequency: c1 (index 0, six occurrences), c2 (index 1). The
% clause ~p(X,Y) | w(c1) gets at most 3 instances (ground_inst_cap 3, l1 = l2 =
% 2): stage 0 (0,0); stage 1 with the first position at index 1: (1,0), (1,1);
% so the instances are (c1,c1), (c2,c1), (c2,c2), and (c2,c2) with p(c2,c2) and
% ~w(c1) gives the proof. The earlier walk made (0,0), (0,1), (1,0) and no proof.
fof(a1,axiom,p(c2,c2)).
fof(a2,axiom,s(c1)).
fof(a3,axiom,t(c1)).
fof(a4,axiom,u(c1)).
fof(a6,axiom,![X,Y]: (~p(X,Y) | w(c1))).
fof(a7,axiom,~w(c1)).
