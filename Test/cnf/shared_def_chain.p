% A chain of shared definitions: with cnf_naming 4 the definition of fa uses $df2 of fb, whose
% definition uses $df1 of fc; with cnf_naming 8 the step fa_$sk itself contains $df1 of fb.
fof(fa,axiom,![X]: (((((a(X)<=>b(X)) & (c(X)<=>d(X))) | (e(X)<=>f(X))) & (g(X)<=>h(X))) <=> v2(X))).
fof(fb,axiom,![X]: ((((a(X)<=>b(X)) & (c(X)<=>d(X))) | (e(X)<=>f(X))) <=> v1(X))).
fof(fc,axiom,![X]: (((a(X)<=>b(X)) & (c(X)<=>d(X))) <=> v3(X))).
fof(f1,axiom,a(k) & b(k) & c(k) & d(k) & g(k) & h(k)).
fof(goal,conjecture,v2(k)).
