% The input's own function symbol '+' and the arithmetic $sum in one proof:
% the clause lines print '+' as '+' and $sum as $sum.
cnf(a,axiom,p($sum(X,1),'+'(c,d))).
cnf(b,axiom,'<'(c,d)).
cnf(g,negated_conjecture,~p($sum(c,1),'+'(c,d)) | ~'<'(c,d)).
