% A cnf clause with the role conjecture is negated, as a fof conjecture: its
% free variable X is existential, so ~p(X) for all X contradicts p(a).
cnf(a,axiom,p(a)).
cnf(question,conjecture,p(X)).
