% Inst-Gen over several rounds and a ground set that needs a SAT solver:
% three pigeons, two holes; a pigeon is in one of the holes (one clause with a
% variable), two of the three pigeons are never in the same hole.
fof(c1,axiom,![X]:(in(X,h1) | in(X,h2))).
fof(c2,axiom,![H]:(~in(p1,H) | ~in(p2,H))).
fof(c3,axiom,![H]:(~in(p1,H) | ~in(p3,H))).
fof(c4,axiom,![H]:(~in(p2,H) | ~in(p3,H))).
