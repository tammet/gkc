% ground_trig_noskolem: in the clause g(X) | ~e(X,Y) | ~h(Z) | s(sk(X,Y,Z),X,Y,Z)
% of the rule below only the Skolem term sk(X,Y,Z) has all three variables, so
% it is the single trigger; it has no ground instance, and the clause makes no
% instance. With the key the trigger is e(X,Y), h(Z), and the proof uses the
% instance against the last axiom. Unsatisfiable.
fof(a1,axiom,e(f(a),f(b))).
fof(a2,axiom,h(f(c))).
fof(a3,axiom,~g(f(a))).
fof(r,axiom,![X,Y,Z]: ((e(X,Y) & h(Z) & ~?[L]: s(L,X,Y,Z)) => g(X))).
fof(a4,axiom,![L,Y,Z]: ~s(L,f(a),Y,Z)).
