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
