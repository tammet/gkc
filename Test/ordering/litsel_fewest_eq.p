% fewest_inferences with equality, with the key rewrite 0 (else f(a)=b
% rewrites c3 at its pick). c1 and c2 are picked first and stay
% active; c3 is picked last. Counts at the activation of c3:
%   q(h(f(a),f(a))): paramodulation of f(a)=b into its two occurrences of
%                    f(a): 2
%   X != f(Y):       equality resolution (X=f(Y)) and paramodulation of
%                    f(a)=b into f(Y): 2
%   g(Z) = d:        paramodulation from g(Z) into ~q(g(e)) of c2: 1
% g(Z) = d is selected.
cnf(c1,axiom,f(a)=b).
cnf(c2,axiom,~q(g(e))).
cnf(c3,axiom,(q(h(f(a),f(a))) | X != f(Y) | g(Z) = d)).
