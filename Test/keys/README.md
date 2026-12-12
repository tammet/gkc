# Cases of the strategy keys

The cases `key_*` of Test/regress_cases.tsv cover the strategy keys that had no
case of their own. Each case sets one key and checks its effect where a small
input shows one: a result, an answer, a line of the output, or a statistic
printed with `-print 15`. Each case runs in under 1 s.

The problems of this folder:

* answers3.txt: three answers; the key `max_answers`.
* up_chain_unsat.p: a chain of unit cuts; the key `unit_propagate`.
* up_backsubsume_sat.p: a unit that subsumes a two-literal clause; the key
  `unit_backsubsume`.
* variant_hash_unsat.p: a unit and a literal that are variants with other
  variable numbers; the key `unit_variant_hash`.
* pre_sine_g.p: a symbol in five formulas; the input key `pre_sine_g` (2 of 6
  formulas kept without it, 6 of 6 with the value 5).
* cc_two_conflicts_unsat.p: two independent congruence conflicts; the key
  `ground_cc_conflicts` (1 or 2 conflict clauses in one closure).

Three keys have a case that checks only that the key is accepted (no warning
"unknown setting") and the proof is found: `total_dseconds`,
`arith_inst_max_vars` and `arith_inst_depth_limit`. No small input of Test/ or
Examples/ shows an effect of the last two.
