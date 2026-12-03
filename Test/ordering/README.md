# Tests of the term ordering

gkc orders the two sides of an equation with `wr_order_eqterms`
(Reasoner/strat.c). The result decides which side may rewrite and which
sides paramodulation uses.

o1_cases.p is the input of the self test of the ordering (strategy key
`order_selftest`, see Doc/strategy_reference.md). The test runs under the
ordering of the key `term_ordering`: the regress cases `order_cases` (KBO,
the default) and `order_cases_weight_lex`. Under KBO the test also compares
every pair with a second, direct implementation of the definition. Each `ord(A,B,R)` clause
states the result for `A` against `B`, worked out by hand from the code:
1 `A` greater, 2 `B` greater, 3 neither (also for equal terms). `ordw` and
`ordk` state a result that holds only under `weight_lex` and only under KBO
(cases c24 and c24v). `ordnot3`
states a pair that the order of two symbols decides; the order of two
symbols is the order of their gints, which the input does not fix. The
test then checks properties over all terms of the file and their
subterms: antisymmetry, transitivity, the subterm property, totality on
ground pairs, stability under bindings of one variable (to ground terms,
terms with variables and a variable), the agreement of a comparison under
bindings with the comparison of the built instances, and monotony in the
`ctx` contexts. Test/regress.py runs it (case `order_cases`).

The test also checks one built case, the line `ORD_MANYVARS`: a term with
more distinct variables than the counted variable lists of the ordering
hold. The variable condition cannot be tested then, and the result must be
3; it counts as one of the cases.

o2_kbo_schemes.p is the input of the self test under E's scheme of KBO
(`kbo_weights` "invfreqrank", `kbo_precedence` "invfreq", or the short form
`kbo_scheme` "invfreq"): the occurrences
in the file decide the weights and the precedence; `ordf(A,B,R)` states a
result under this scheme. The test prints the weights and the precedence of
the symbols (`ORD_KBO_SCHEME`) and whether they are admissible. The cases of
o1_cases.p apply only to the equal weights and the precedence fields_gint.

The other files are minimal problems with equality. Each is unsatisfiable
(the status comment: E and Vampire agree).

* u1 to u4: unorientable equations and the test of the ordering after
  unification. u5: the test of the "into" literal (`para_into_ordered` 2)
  leaves out a step into the smaller side of an equation.
* v1 to v10: an equation with a variable side (`X = a`, `X = Y`,
  `X = f(Y)`). Paramodulation uses a variable side as the side it starts
  from, in both directions (from the given clause and into it).
* s1 to s10: the variable of such an equation also occurs in another
  literal of its clause (positive, negative, under a function symbol, in
  the negated conjecture). gkc leaves out the steps from such a variable
  side, as Vampire does. With the strategy `negative_pref`, s1 and s4 end
  without a proof by this condition (regress cases with the expected result
  noproof); the automatic strategy proves them.

* q1 and q2: the two examples of defect 3 of the study of the strategies,
  for `query_focus` and the key `sos_ordering`.

The regress cases `ord_*` run all of them with the automatic strategy, and
some with a fixed strategy. With the strategy `query_focus` (set of
support), v2, v3, v4, v6 and s1 to s4 end without a proof: their proofs
need a step between two clauses that are not in the set of support.

* litsel_*: the selectors `single_best`, `unique_max_or_complex` and
  `fewest_inferences` of the key `literal_selection` (regress cases
  `order_literal_*`). litsel_single_best_nonmax: a selected positive
  equation that is not maximal, used in a paramodulation under X=b.
  litsel_unique_max_head: a unique maximal positive beside a negative.
  litsel_max_vs_avoid: a maximal negative whose predicate occurs
  positively, against a negative that avoids it. litsel_satisfiable: a
  satisfiable control. litsel_fewest_res and litsel_fewest_eq: fixed active
  sets with the counts of `fewest_inferences` written in the files.

* conj_weight.p: the key `conj_sym_weight` changes the given order (regress cases
  `order_conj_weight_on`, `order_conj_weight_off`): without it -r(X) | s(g(g(X)))
  is given before -r(X) | q(f(f(f(X)))), with it the clause of the query symbols
  q and f comes first. The cases `order_conj_alt_*` check the schedule key
  `conj_sym_weight_alt`: the runs of iterations 1, 3 and 5 get conj_sym_weight 20,
  those of 2 and 4 none.
