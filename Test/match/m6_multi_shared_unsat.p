% Triggers modulo the classes (ground_match 5): a multi-trigger f(X,Y), g(Y,Z)
% with the shared variable Y; f(k(a),b) binds Y to the class of b, and g(c,k(d))
% is found in the use list of c, a member of that class (b = c from a non-unit
% clause, true in the model); X and Z take compound terms.
fof(a1,axiom,p(f(k(a),b))).
fof(a2,axiom,q(g(c,k(d)))).
fof(a3,axiom,(s | b = c)).
fof(a4,axiom,~s).
fof(a5,axiom,![X,Y,Z]: (~p(f(X,Y)) | ~q(g(Y,Z)) | r)).
fof(a6,axiom,~r).
