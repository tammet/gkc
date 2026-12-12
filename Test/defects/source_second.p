% The second input file of the case tptp_source_two_inputs: the proof names
% this file as the source of ax2 and g, and the first file as the source of ax1.
fof(ax2,axiom,![X]:(p(X)=>q(X))).
fof(g,conjecture,q(c)).
