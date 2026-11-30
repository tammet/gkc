% The key instgen_dismatch on a reachability problem without function symbols: the
% rule ~r(X) | ~e(X,Y) | r(Y), the start r(n0), the goal ~r(n15), and the edges of
% a chain n0 .. n15 with 24 more edges at random (Python random.seed(3)). Inst-Gen
% meets the same instance of the rule from an r literal and from an e literal; the
% constraints block the repeats, and the proof is still found. Made by a script of
% 2026-11-30.
fof(e0,axiom,e(n0,n1)).
fof(e1,axiom,e(n0,n8)).
fof(e2,axiom,e(n1,n2)).
fof(e3,axiom,e(n1,n4)).
fof(e4,axiom,e(n1,n9)).
fof(e5,axiom,e(n2,n0)).
fof(e6,axiom,e(n2,n3)).
fof(e7,axiom,e(n2,n5)).
fof(e8,axiom,e(n3,n4)).
fof(e9,axiom,e(n4,n5)).
fof(e10,axiom,e(n5,n6)).
fof(e11,axiom,e(n6,n7)).
fof(e12,axiom,e(n6,n8)).
fof(e13,axiom,e(n7,n4)).
fof(e14,axiom,e(n7,n6)).
fof(e15,axiom,e(n7,n8)).
fof(e16,axiom,e(n8,n5)).
fof(e17,axiom,e(n8,n9)).
fof(e18,axiom,e(n8,n13)).
fof(e19,axiom,e(n9,n10)).
fof(e20,axiom,e(n9,n13)).
fof(e21,axiom,e(n10,n0)).
fof(e22,axiom,e(n10,n3)).
fof(e23,axiom,e(n10,n11)).
fof(e24,axiom,e(n11,n3)).
fof(e25,axiom,e(n11,n12)).
fof(e26,axiom,e(n11,n15)).
fof(e27,axiom,e(n12,n0)).
fof(e28,axiom,e(n12,n4)).
fof(e29,axiom,e(n12,n11)).
fof(e30,axiom,e(n12,n13)).
fof(e31,axiom,e(n13,n7)).
fof(e32,axiom,e(n13,n12)).
fof(e33,axiom,e(n13,n14)).
fof(e34,axiom,e(n14,n4)).
fof(e35,axiom,e(n14,n15)).
fof(e36,axiom,e(n15,n6)).
fof(e37,axiom,e(n15,n8)).
fof(e38,axiom,e(n15,n12)).
fof(start,axiom,r(n0)).
fof(goal,axiom,~r(n15)).
fof(rule,axiom,![X,Y]: (~r(X) | ~e(X,Y) | r(Y))).
