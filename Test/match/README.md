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
* m5, m6, m7: the value 5, triggers modulo the classes of the congruence
  closure (with `ground_cc`), in the check of the input clauses.
  m5: the trigger h(X,e) matches h(k(c),d) only modulo d = e (a non-unit
  clause, true in the model); X takes k(c). The value 4 makes no instance.
  m6: the multi-trigger f(X,Y), g(Y,Z) with the shared variable Y; g(c,k(d))
  is found in the use list of c, a member of the class of b (b = c). The value
  4 makes no instance.
  m7: commutativity of f and the goal f(f(a,b),c) = f(c,f(b,a)): the unit
  equation is instantiated from the terms of the goal (the values 4 and 5).
  The first versions of m5 and m6 did not separate the values 4 and 5:
  value 4 found the binding through the Bool term r(X) of the other
  literal (it matched the atom r(k(c))), or the grounding by constants
  gave it, and a unit equation b = c may rewrite the input before the
  grounding. The final tests have a ground other literal, compound
  bindings and the equality in a non-unit clause.
* m8: the deadline inside the rounds of matching: the rule p(X) => p(g(X,X))
  doubles the term in each round; the check with 500 ms must stop near its
  deadline (the case runs with a limit of 5 s). The earlier binary stops here
  too; the case that showed the defect is the TPTP problem SWX038+1 (a check of
  5 s took 12.2 s: the table of terms was built anew and sorted in every round,
  and the term ids of the closure read no deadline; now 5.4 s).
* m9, m10: the value 6 (the linear rule of cvc5's multi-triggers). m9: the
  multi-trigger p(X,Y), q(Y,Z), r(Z,W) over 30 terms p(a_i,b), 30 terms q(b,c_j)
  and one r(c7,d): value 6 makes the instance and the proof in 141 steps of the
  join; value 5 makes 231 steps and 64 instances (the budget of a clause in a
  round) without the proof. m10: the needed instance has X = a1, and the first
  match of the round takes a0; the linear rule must not lose the a1 match (a
  repeat uses no term): the proof is found with value 6 (and with 5).
* m11: a clause changed by cnf_eq_res_del (the rule p(X) & Y = X => q(Y)
  becomes ~p(X) | q(X)) is a source of the matching. Its needed instance has
  X = f(a), which the seed (the constants) does not give. The earlier binary
  took such a clause for a derived clause and left it out of the matching (no
  proof); now the proof is found.
* m12: ground_trig_noskolem. In the clause g(X) | ~e(X,Y) | ~h(Z) |
  s(sk(X,Y,Z),X,Y,Z) only the Skolem term covers all variables, so it is the
  single trigger and has no ground instance: no proof without the key. With
  the key the trigger is e(X,Y), h(Z), and the proof is found.
* m13: ground_trig_order. The literal order gives the multi-trigger goal(X0),
  r, r, r, whose join over 36 facts r(..) spends the budget of 64 per round
  before the needed match (460 steps, no proof). With the key the trigger is
  the two t terms of three variables each (32 steps, proof). The clausifier puts
  the conjuncts of a condition in reverse order, so the t conditions come first
  in the formula.
* m14: ground_seed_ground_only with ground_match 6. The rule has the trigger
  v(X2,X1,X3), v(Y2,Y1,Y3), and the needed match pairs the two terms of the
  axiom h. The seed instances of w0 and w1 add terms like v(k,k,k); under the
  linear rule a needed term is spent first on a new instance with such a term
  (no proof, 72 ground clauses). With the key the seed holds only the ground
  clauses, and the proof is found (34 ground clauses). The case
  match_m14_seed_on_search runs without ground_sat_input_only, so the search
  loads its clauses before the check; the earlier binary grounded them there
  by the list of constants, and the seed came back (no proof, 71 ground
  clauses).
* m15: a trigger term with a symbol of no ground term. Only f(X,Y,Z) covers
  the three variables of the rule's clause, and no ground f term exists, so
  the clause makes no instance (no proof). ground_trig_noskolem 2 leaves f out
  while p(X,Y), q(Z) cover the variables; ground_trig_multi 1 adds that
  multi-trigger beside the single trigger. Both prove it. The cases run with
  ground_seed_ground_only 1, since the seed instance would make a ground f term.
* m16: ground_eq_res. The rule's clause ~p(X) | Y != X | q(X) has Y only in
  the equation, so no trigger covers it, and with ground_seed_ground_only 1
  there is no instance (no proof). With the key the check reads the copy
  ~p(X) | q(X) and proves the task; the proof cites the step from the original
  clause to the copy (reflexivity), and E checks it.
* m17: ground_trig_free. The clause X = a | X = b has its variable only in
  equations, so no trigger covers it and the matching gives no instance (no
  proof). With the key X takes the constants of the list, and the instance for
  c meets a != c and b != c (a proof).
* m18: ground_match_new_only. With a budget of 1 instance per clause and round,
  the first instance tried for ~p(X) | p(f(X)) adds nothing to the set, the
  budget is used, and the check ends without a proof. With the key that
  instance is not counted, the second one is made, and the check finds the
  proof.

