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
