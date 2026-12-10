% A formula fa uses the definitions $df1, $df2 that fb introduced first (shared, cnf_naming 2):
% the step fa_$sk cites them under the names fb_$df1, fb_$df2. The proof uses fb too.
fof(fa,axiom,![X]: ((((a(X)<=>b(X)) & (c(X)<=>d(X))) & (g(X)<=>h(X))) <=> v2(X))).
fof(fb,axiom,![X]: ((((a(X)<=>b(X)) & (c(X)<=>d(X))) & (e(X)<=>f(X))) <=> v1(X))).
fof(f1,axiom,a(k) & b(k) & c(k) & d(k) & g(k) & h(k)).
fof(goal,conjecture,v2(k)).
