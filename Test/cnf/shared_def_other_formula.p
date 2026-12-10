% As shared_def_cited.p, but the proof does not use fb: the definitions fb_$df1, fb_$df2 that
% the definition of fa uses are printed and cited, though fb is not an input of the proof.
fof(fa,axiom,![X]: ((((a(X)<=>b(X)) & (c(X)<=>d(X))) & (g(X)<=>h(X))) <=> v2(X))).
fof(fb,axiom,![X]: ((((a(X)<=>b(X)) & (c(X)<=>d(X))) & (e(X)<=>f(X))) <=> v1(X))).
fof(f1,axiom,v2(k) & g(k)).
fof(goal,conjecture,h(k)).
