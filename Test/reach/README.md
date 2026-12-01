# Grounding over reachable atoms (`ground_match` 7)

Small problems for the check of the input clauses with `ground_match` 7. The
cases are in `Test/regress_cases.tsv` (names `reach_*`).

* r1: a chain of states; value 3 makes no instance, value 7 follows the chain.
  A clause of five variables with an unreachable condition gets no instance.
* r2: a clause without a negative literal gets all its tuples.
* r3: a variable in no negative literal takes every constant.
* r4: a clause of negative literals only.
* r5: a satisfiable set; the rounds end and no proof follows.
* r6: a negative equation matches c = c.
* r7: a function symbol; the value does nothing.
* r8: an atom that is first in the set with a negative sign only, and later
  gets a positive sign, must start the matches of a rule.
* r9: no constant; the full grounding is one instance of every clause.
* r10: a chain through a function symbol; the goal needs an atom of depth 3:
  no proof with `ground_reach_depth` 2, a proof with 3, nothing without the key.
* r11: a Skolem function in a conclusion (depth 1).
* r12: a variable in no negative literal takes a compound ground term of the
  set (f(a)).
* r13: an equation that only the closure of the solve uses (`ground_cc` 1).
