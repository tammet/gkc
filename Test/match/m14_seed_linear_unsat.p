% ground_seed_ground_only with ground_match 6 (the linear rule). The rule below has
% the trigger v(X2,X1,X3), v(Y2,Y1,Y3); the needed match pairs the two terms of the
% axiom h. The seed (one instance of each clause with variables under the most
% frequent constant) adds terms v(k,k,k) and the like through the clauses w0, w1;
% under the linear rule a needed term is spent first on a new instance with a seed
% term, and the check finds no proof. With the key the seed holds only the ground
% clauses, and the proof is found. Unsatisfiable.
fof(pe,axiom,pt(e)).
fof(g,axiom,v(a,b,c) != v(d,e,f)).
fof(pa,axiom,pt(a)).
fof(r,axiom,![X1,X2,X3,Y1,Y2,Y3]: ((v(X2,X1,X3) = v(Y2,Y1,Y3) & pt(X1) & pt(Y1)) => v(X1,X2,X3) = v(Y1,Y2,Y3))).
fof(pf,axiom,pt(f)).
fof(pd,axiom,pt(d)).
fof(pb,axiom,pt(b)).
fof(h,axiom,v(b,a,c) = v(e,d,f)).
fof(pc,axiom,pt(c)).
fof(w0,axiom,![X]: (pt(X) => w(v(d,X,e)))).
fof(w1,axiom,![X]: (pt(X) => w(v(X,X,X)))).
