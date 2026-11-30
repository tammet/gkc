% The key instgen_dismatch: blocked instances that must not lose the proof. A
% binary counter of 6 bits over s0, s1 (the rule j increments a state whose
% lowest j-1 bits are s1 and whose bit j is s0), the start p(s0,..,s0) and the
% goal ~p(s1,..,s1). Inst-Gen meets the same instances of the rules again as the
% models change: without the key 340 instances, with it 125 and 215 blocked; the
% proof is found in both. Made by a script of 2026-11-30.
fof(start,axiom,p(s0,s0,s0,s0,s0,s0)).
fof(goal,axiom,~p(s1,s1,s1,s1,s1,s1)).
fof(r1,axiom,![X1,X2,X3,X4,X5]: (~p(X1,X2,X3,X4,X5,s0) | p(X1,X2,X3,X4,X5,s1))).
fof(r2,axiom,![X1,X2,X3,X4]: (~p(X1,X2,X3,X4,s0,s1) | p(X1,X2,X3,X4,s1,s0))).
fof(r3,axiom,![X1,X2,X3]: (~p(X1,X2,X3,s0,s1,s1) | p(X1,X2,X3,s1,s0,s0))).
fof(r4,axiom,![X1,X2]: (~p(X1,X2,s0,s1,s1,s1) | p(X1,X2,s1,s0,s0,s0))).
fof(r5,axiom,![X1]: (~p(X1,s0,s1,s1,s1,s1) | p(X1,s1,s0,s0,s0,s0))).
fof(r6,axiom,(~p(s0,s1,s1,s1,s1,s1) | p(s1,s0,s0,s0,s0,s0))).
