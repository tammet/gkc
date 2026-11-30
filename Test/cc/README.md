# Tests of the congruence closure of the ground step (the key ground_cc)

Each problem is refuted at the check of the input clauses by the ground step:
PicoSAT gives a model of the ground clauses, the closure finds a conflict with
the equality theory, and its conflict clause makes the ground set unsatisfiable.

* c1: a = b, f(a) != f(b): one congruence step; the conflict clause
  a != b | f(a) = f(b) (2 literals).
* c2: a = b, b = c, p(a), ~p(c): a true and a false atom of one class.
* c3: a = b, g(f(a)) != g(f(b)): two congruence steps; the explanation is the
  one input equality (2 literals).
* c4: a != b as a unit of the input is a false equality atom; a = c and b = c
  put a and b into one class.
* c5: p(a,d), ~p(b,d), a = b: a predicate atom with equal arguments in two
  polarities; the conflict clause a != b | ~p(a,d) | p(b,d) (3 literals).
* c6: satisfiable modulo equality: no conflict.
* c7: a generated finite algebra (30 constants, the addition modulo 30 as a
  table of ground equations with one entry changed, associativity, and the
  distinctness of the constants). The check of the input clauses with the share
  of a slice of 0.1 s (0.02 s) ends without a proof; with its own time
  (`ground_sat_input_ms` 2000) the closure (about 30 ms) gives the proof.
* c8: with a unit strategy (res_arglen_limit 1) the loading of the run leaves out
  the non-unit clause a = b | p; the check with its own time grounds every input
  clause, and the closure refutes the set.
* c9: a generated chain: 2000 constants, the equalities c_i = c_(i+1) in a
  random order, the terms f(c_i), h(f(c_i)), g(c_i,c_j), and f(c0) != f(c1999).
  The merges change the signatures of many terms. A signature table that keeps
  the entries of terms under their old signatures missed congruent pairs here
  and found no conflict; with one entry per current signature the closure gives
  the conflict and the proof.
* c10: a generated chain of 200 equalities for the key `ground_cc_check`: after
  the merges, a naive closure of the same true equalities is computed apart and
  the class counts are compared (`stat_ground_cc_check_diff` 0). With the old
  entries of the signature table kept (the fault repaired in the commit of c9)
  the difference is 8.
* c6 with `ground_sat_input_only` 1: only the check of the input clauses makes
  the step (`stat_ground_sat_steps` 1) and grounds (4 ground clauses; 5 without
  the key, when the run grounds too).
