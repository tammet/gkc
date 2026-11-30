% The repeated pure-literal filter (ground_pure) on a long chain: a binary counter of
% 17 bits over the constants s0, s1, without a goal (satisfiable). The rule j increments
% a state whose lowest j-1 bits are s1 and whose bit j is s0. Its full grounding is a chain of
% 2^17-1 implications; the filter removes it layer by layer from the top state. Made by a
% script of 2026-11-30. A filter that makes a full pass over all clauses per layer needs
% about (2^17)^2 steps here; the work list needs one pass.
fof(start,axiom,p(s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0)).
fof(r1,axiom,![X1,X2,X3,X4,X5,X6,X7,X8,X9,X10,X11,X12,X13,X14,X15,X16]: (~p(X1,X2,X3,X4,X5,X6,X7,X8,X9,X10,X11,X12,X13,X14,X15,X16,s0) | p(X1,X2,X3,X4,X5,X6,X7,X8,X9,X10,X11,X12,X13,X14,X15,X16,s1))).
fof(r2,axiom,![X1,X2,X3,X4,X5,X6,X7,X8,X9,X10,X11,X12,X13,X14,X15]: (~p(X1,X2,X3,X4,X5,X6,X7,X8,X9,X10,X11,X12,X13,X14,X15,s0,s1) | p(X1,X2,X3,X4,X5,X6,X7,X8,X9,X10,X11,X12,X13,X14,X15,s1,s0))).
fof(r3,axiom,![X1,X2,X3,X4,X5,X6,X7,X8,X9,X10,X11,X12,X13,X14]: (~p(X1,X2,X3,X4,X5,X6,X7,X8,X9,X10,X11,X12,X13,X14,s0,s1,s1) | p(X1,X2,X3,X4,X5,X6,X7,X8,X9,X10,X11,X12,X13,X14,s1,s0,s0))).
fof(r4,axiom,![X1,X2,X3,X4,X5,X6,X7,X8,X9,X10,X11,X12,X13]: (~p(X1,X2,X3,X4,X5,X6,X7,X8,X9,X10,X11,X12,X13,s0,s1,s1,s1) | p(X1,X2,X3,X4,X5,X6,X7,X8,X9,X10,X11,X12,X13,s1,s0,s0,s0))).
fof(r5,axiom,![X1,X2,X3,X4,X5,X6,X7,X8,X9,X10,X11,X12]: (~p(X1,X2,X3,X4,X5,X6,X7,X8,X9,X10,X11,X12,s0,s1,s1,s1,s1) | p(X1,X2,X3,X4,X5,X6,X7,X8,X9,X10,X11,X12,s1,s0,s0,s0,s0))).
fof(r6,axiom,![X1,X2,X3,X4,X5,X6,X7,X8,X9,X10,X11]: (~p(X1,X2,X3,X4,X5,X6,X7,X8,X9,X10,X11,s0,s1,s1,s1,s1,s1) | p(X1,X2,X3,X4,X5,X6,X7,X8,X9,X10,X11,s1,s0,s0,s0,s0,s0))).
fof(r7,axiom,![X1,X2,X3,X4,X5,X6,X7,X8,X9,X10]: (~p(X1,X2,X3,X4,X5,X6,X7,X8,X9,X10,s0,s1,s1,s1,s1,s1,s1) | p(X1,X2,X3,X4,X5,X6,X7,X8,X9,X10,s1,s0,s0,s0,s0,s0,s0))).
fof(r8,axiom,![X1,X2,X3,X4,X5,X6,X7,X8,X9]: (~p(X1,X2,X3,X4,X5,X6,X7,X8,X9,s0,s1,s1,s1,s1,s1,s1,s1) | p(X1,X2,X3,X4,X5,X6,X7,X8,X9,s1,s0,s0,s0,s0,s0,s0,s0))).
fof(r9,axiom,![X1,X2,X3,X4,X5,X6,X7,X8]: (~p(X1,X2,X3,X4,X5,X6,X7,X8,s0,s1,s1,s1,s1,s1,s1,s1,s1) | p(X1,X2,X3,X4,X5,X6,X7,X8,s1,s0,s0,s0,s0,s0,s0,s0,s0))).
fof(r10,axiom,![X1,X2,X3,X4,X5,X6,X7]: (~p(X1,X2,X3,X4,X5,X6,X7,s0,s1,s1,s1,s1,s1,s1,s1,s1,s1) | p(X1,X2,X3,X4,X5,X6,X7,s1,s0,s0,s0,s0,s0,s0,s0,s0,s0))).
fof(r11,axiom,![X1,X2,X3,X4,X5,X6]: (~p(X1,X2,X3,X4,X5,X6,s0,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1) | p(X1,X2,X3,X4,X5,X6,s1,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0))).
fof(r12,axiom,![X1,X2,X3,X4,X5]: (~p(X1,X2,X3,X4,X5,s0,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1) | p(X1,X2,X3,X4,X5,s1,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0))).
fof(r13,axiom,![X1,X2,X3,X4]: (~p(X1,X2,X3,X4,s0,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1) | p(X1,X2,X3,X4,s1,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0))).
fof(r14,axiom,![X1,X2,X3]: (~p(X1,X2,X3,s0,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1) | p(X1,X2,X3,s1,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0))).
fof(r15,axiom,![X1,X2]: (~p(X1,X2,s0,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1) | p(X1,X2,s1,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0))).
fof(r16,axiom,![X1]: (~p(X1,s0,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1) | p(X1,s1,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0))).
fof(r17,axiom,(~p(s0,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1,s1) | p(s1,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0,s0))).
