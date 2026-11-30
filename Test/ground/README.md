# The options of the ground step

Unit problems of the options of the key `ground_sat` (Reasoner/prop.c,
Reasoner/groundsat.c). The comment of each file gives the expected ground set
or list, worked out by hand. The regress cases are in `Test/regress_cases.tsv`
(names `ground_*`).

* a1: a refutation that needs the instance with two different constants (a, b).
* a2: of two variables, the one in more literals gets `ground_inst_l1`
  constants; with the limits the other way the ground set is satisfiable.
* b1: the three orders of the list of constants (`ground_const_order`).
* c1: the limits by the kind of a clause (`ground_inst_kind`): the question
  gets the full limit, another input clause half of it.
* c2: the counters of the ground clauses by the kind of their clause
  (question and assumption, other input, active, passive) on a short search.
* d1: the stages of the largest index (`ground_stages`) and the cap
  `ground_sat_clauses`.
* d2: non-ground splitting before grounding (`ground_split`): a clause of four
  variables split twice; the TPTP proof prints the definitions of the new
  predicates.
* d3: `ground_split` on a derived clause of three variables (a short search).
* e1: constants by argument places (`ground_const_pos`), counted by hand.
* e2: `ground_const_pos` on derived clauses (a short search), by the counter of
  the restricted variables.
* f1: the repeated pure-literal filter on the ground clauses (`ground_pure`),
  by hand: 6 ground clauses without the key, 4 with it.
* c2 again with `ground_pure` (regress cases `ground_f2_*`): on the short search
  every chain of the ground set ends in a pure literal, so the filter removes
  all 36 ground clauses, the 8 instances of the kept clauses among them.
* c2 also with `ground_inst_kind` 2 and 3 (passive clauses get no instance):
  the counters by hand.
* c2 with `ground_inst_budget`, counted by hand (4 constants a, b, c, d):
  [8,4,2,1,0]: the question clause 4 instances (only 4 constants), the four
  ground hypotheses 1 each (qa 8), the five other axioms 2 each (input 10),
  the two derived clauses that are given 1 each (active 2), kept clauses none.
  [1,1,1,2,0]: qa 5, input 5, active 4. In the experiment mode with a cap of 6
  ground clauses the question and the assumptions take all 6 (the order of
  the kinds).
* g1: the order of the tuples inside a stage, worked out by hand. The list of
  constants is c1, c2 (by frequency). The clause ~p(X,Y) | w(c1) gets at most
  3 instances (`ground_inst_cap` 3, `ground_inst_l1` = `ground_inst_l2` = 2):
  stage 0 gives (0,0); stage 1 with the first position at index 1 gives (1,0)
  and (1,1). The instance (c2,c2) meets p(c2,c2) and ~w(c1). The earlier walk
  made (0,0), (0,1), (1,0) and found no proof. A propositional atom of the
  input counts as a constant of the list (an atom g took the place of c2 in a
  first version of the test).
* g2: the first version of g1, kept for the list of constants: the atom g of
  the input is propositional (the parser stores it as $pr(g)) and no constant;
  the list is c1, c2 and the instance (c2,c2) gives the proof. Before the
  repair the list was c1, g, c2, and the limit 2 gave only c1 and g.
* g3: the key `ground_sat_max_len`: the clause p1(X) | ... | p32(X) has 32
  literals. With the default 30 its instances are not made
  (`stat_ground_sat_skipped_len` 1: in the check; while the check is still to come the loading grounds nothing); with 40
  the instance for a meets the units ~pi(a).
* g4: the pure-literal filter (`ground_pure`) on a long chain: a binary counter
  of 17 bits over s0, s1 without a goal; its full grounding is a chain of
  131,072 implications, all removed by the filter layer by layer. The filter
  with a full pass per layer took 26 s (past a check of 5 s); the work list
  takes 0.3 s.
