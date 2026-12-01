# Double cuts: `double_cut_exact` and `double_cut_pick_match`

Small problems for the double cut of a clause by a stored two-literal clause.
The cases are in `Test/regress_cases.tsv` (names `dcut_*`); they read the
counters `stat_dc_*` as well as the result, since ordinary resolution can
prove a case without the cut.

* d1: a rewrite f(a) -> a exposes a cut on the picked clause (`double_cut_exact` 1).
* d2: a resolvent is cut at once (`double_cut_exact` 2).
* d3: the cutter is a variant of two target literals (`double_cut_pick_match` 1).
* d4: the cutter matches a ground target (`double_cut_pick_match` 2); with the
  keys absent no `stat_dc_*` counter is printed.
* d5: the cutter has a variable at an argument place of the index key
  (`double_cut_pick_match` 2).
* d6, d7: two binaries cut the same target, and the lookup finds them by
  different keys. The binary filed first cuts, and the proof names it: c1 in
  d6, c2 in d7 (there c1 is picked and filed later, although it is the first
  input clause).
* n1 to n6 (satisfiable, no proof): a binding in the wrong direction, an
  inconsistent binding, two target variables, two cutters that must not
  remove each other, and two targets that only the matching mode cuts (a
  ground instance, and two cutter variables bound to one target variable).
