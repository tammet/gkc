% A trigger term with a symbol of no ground term. In the clause of the rule below
% only f(X,Y,Z) covers all three variables, so it is the single trigger; no
% ground f term exists before an instance of the clause makes one, and the
% clause makes no instance. ground_trig_noskolem 2 leaves f out while the other
% terms cover the variables (the trigger p(X,Y), q(Z)); ground_trig_multi 1 adds
% the multi-trigger of the other terms beside the single trigger. Both find the
% proof. The cases run with ground_seed_ground_only 1: the seed instance of the
% rule would make a ground f term. Unsatisfiable.
fof(a1,axiom,p(g(a),g(b))).
fof(a2,axiom,q(g(c))).
fof(a3,axiom,~s(g(a))).
fof(r,axiom,![X,Y,Z]: ((p(X,Y) & q(Z)) => (s(X) | h(f(X,Y,Z))))).
fof(a4,axiom,![W]: ~h(W)).
