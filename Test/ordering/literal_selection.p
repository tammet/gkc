% Independent clauses exercise comparisons without input unit simplification.
cnf(incomparable,axiom,(p(f(X)) | p(g(Y)))).
cnf(symmetric,axiom,(f(X)=a | a=f(X) | h(f(X))=a)).
cnf(quality,axiom,(~r(X) | ~r(f(f(X))) | ~s(a) | r(b))).
cnf(horn,axiom,(~hpred(X) | hpred(h(h(X))))).
cnf(diseq,axiom,(X!=Y | ~z(f(X)) | z(Y))).
