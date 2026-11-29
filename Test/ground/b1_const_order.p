% Option b of the ground step: the order of the list of constants. Occurrences: c 4 (axioms),
% g 3 (axioms), e 2 (the question), d 1 (the question), f 1 (a hypothesis, an assumption).
% freq_question_assumption: the most frequent (c), the question by frequency (e, d), the
%   assumptions (f): [c, e, d, f].
% freq_question_assumption_rest: then the rest by frequency (g): [c, e, d, f, g].
% rarest_conjecture: the question, the rarest first (d, e), then the rest by frequency
%   (c, g, f): [d, e, c, g, f].
fof(a1, axiom, p(c,c)).
fof(a2, axiom, q(c,g)).
fof(a3, axiom, r(c)).
fof(a4, axiom, r(g)).
fof(a5, axiom, s(g)).
fof(h1, hypothesis, h(f)).
fof(a6, axiom, ![X]: (~m(X) | t(X))).
fof(c, conjecture, (m(d) | n(e,e))).
