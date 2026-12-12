% Integer formula names: the TPTP proof prints them as integers, and the conjecture 3
% gets the steps '3_$neg' and '3_$sk'.
fof(1,axiom,![X]:(p(X)=>q(X))).
fof(2,axiom,p(c)).
fof(3,conjecture,q(c)).
