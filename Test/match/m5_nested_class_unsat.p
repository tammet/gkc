% Triggers modulo the classes (ground_match 5): the trigger h(X,e) matches the
% term h(k(c),d) only modulo d = e (a non-unit clause, true in the model); X
% takes the compound term k(c), which the grounding by constants does not give,
% and X occurs in no other literal.
fof(a1,axiom,p(h(k(c),d))).
fof(a2,axiom,(s | d = e)).
fof(a3,axiom,~s).
fof(a4,axiom,![X]: (~p(h(X,e)) | r)).
fof(a5,axiom,~r).
