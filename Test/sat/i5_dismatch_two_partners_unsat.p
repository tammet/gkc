% The key instgen_dismatch: the same instance from two partners. The clause
% ~p(X) | q(X) meets p(a) and p(a) | r; both unifiers give the instance
% ~p(a) | q(a), so the one met second is blocked by the constraint X -> a of
% the first. The proof needs a second step, ~q(Y) | s(Y) with ~s(a), and is
% still found. The constant c occurs most, so the grounding with one constant
% uses c and the instances must come from Inst-Gen.
fof(a1,axiom,p(a)).
fof(a2,axiom,(p(a) | r)).
fof(a3,axiom,~s(a)).
fof(a4,axiom,![X]: (~p(X) | q(X))).
fof(a5,axiom,![Y]: (~q(Y) | s(Y))).
fof(c1,axiom,t(c)).
fof(c2,axiom,u(c)).
fof(c3,axiom,v(c)).
fof(c4,axiom,w(c)).
