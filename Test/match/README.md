# Tests of the matching rounds of the ground step (the key ground_match)

The search stops after one given clause (`max_given` 1), so the ground step of
the experiment mode (`ground_sat_exp` 1) has to give the proof. Round 0 is the
grounding with one constant; the rounds after it make instances by matching.

* m1: the instance needs the ground compound term f(a) of the input; the list of
  constants has only a. Both forms (1: the literal ~p(X) against the atom
  p(f(a)); 4: the trigger p(X) against the term p(f(a))) make the one instance,
  and PicoSAT refutes the ground set.
* m2: a clause of three variables; the one ground atom s(c3,c17,c19) gives the
  tuple at once (values 1, 3 and 4), among 20 constants.
* m3: no literal meets an atom of the other sign: the literal form makes no
  instance. The trigger form makes 2, because a trigger does not need the other
  sign (as in cvc5).
* m4: only a trigger gives the instance: the literal form makes none, the
  trigger form 3 (g(X) against g(h(a)), and the atoms as terms).
* m1 also in the normal step (no experiment mode): the matching round at the
  check of the input clauses gives the proof.
