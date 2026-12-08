cnf(satellite1,axiom,p(a)).
cnf(satellite2,axiom,q(a)).
cnf(satellite3,axiom,~r(a)).
cnf(nucleus,axiom,(~p(X) | ~q(X) | r(X) | s(X))).
