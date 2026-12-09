% deriv_depth_weight: a proof with a unit-resulting resolution step, a
% demodulation step and the goal clause. URR on the nucleus with q(a) and
% r(a) gives s(f(a)), which f(a) = b rewrites to s(b).
cnf(eq,axiom,f(a) = b).
cnf(nucleus,axiom,~q(X) | ~r(X) | s(f(X))).
cnf(qa,axiom,q(a)).
cnf(ra,axiom,r(a)).
cnf(st,axiom,~s(b) | t(c)).
cnf(goal,negated_conjecture,~t(c)).
