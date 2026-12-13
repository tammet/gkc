# GKC Strategies, Heuristics, and Portfolio Internals

This document explains how gkc analyzes an input problem, constructs and
executes strategy portfolios, weighs and selects clauses, selects literals,
orders equalities, and balances incomplete heuristics against complete fallback
strategies. For user-facing JSON syntax, see `Doc/strategy_reference.md`.

Primary source files:

* `Reasoner/analyze.c`: pre-search problem analysis (`wr_analyze_clause_list`),
  summed stats (`sin_*`), and automatic guide assembly (`make_auto_guide`).
* `Reasoner/makeguide.c`: the writer of the runs (`make_auto_runs`) from the tables of `Reasoner/schedule/` for UEQ,
  equality (FEQ), and non-equality (FNE) portfolios.
* `Reasoner/guide.c`: JSON guide parser (`wr_parse_guide_*`; `wr_parse_guide_section`
  maps the keys of one run onto `glb` fields).
* `Reasoner/clmeta.c`: clause weighting (`wr_calc_clause_weight`) and clause
  metablock computation (`wr_calc_clause_meta`).
* `Reasoner/clstore.c`: multi-queue clause storage and picking
  (`clpick_queues`, priority queues, `hyper_queue`).
* `Reasoner/strat.c`: literal selection (`wr_calc_clause_resolvability`,
  `wr_calc_atom_hardness`).
* `Reasoner/order.c`: the term ordering of equalities (`wr_order_eqterms`,
  `wr_kbo_cmp`).
* `Reasoner/rgenloop.c`: given-clause loop, phase transitions, and endgame
  mode.

## 1. End-to-End Strategy Wiring

A search run flows through five stages:

```text
Input clauses (local_db [+ kb_db])
  -> wr_analyze_clause_list() & make_sum_input_stats()   [analyze.c: sin_* stats]
  -> make_auto_guide() -> make_auto_runs()              [analyze.c + makeguide.c: JSON]
  -> wr_parse_guide_str() / wr_parse_guide_file()        [guide.c: cJSON tree]
  -> per-iteration glb setup in wg_run_reasoner()        [rmain.c + guide.c]
  -> wr_genloop()                                        [rgenloop.c + strat.c + clstore.c]
```

### Stage A: Input Analysis (`Reasoner/analyze.c`)

Before forking workers, `wr_analyze_clause_list()` walks all input clauses
(merging local and shared-KB counts in `make_sum_input_stats()`) and populates
`sin_*` summary fields on `analyze_g`:

* Clause counts by kind/role: `sin_clause_count`, `sin_rule_clause_count`,
  `sin_fact_clause_count`, `sin_goal_count`, `sin_neg_goal_count`,
  `sin_pos_goal_count`, `sin_posunit_goal_count`, `sin_assumption_count`,
  `sin_axiom_count`.
* Structural shape: `sin_unit_clause_count`, `sin_horn_clause_count`,
  `sin_pos_clause_count`, `sin_neg_clause_count`, `sin_poseq_clause_count`,
  `sin_negeq_clause_count`, `sin_unitposeq_clause_count`,
  `sin_chain_clause_count`, min/max/average length, depth, size, and variable
  counts.
* Feature flags: `in_has_fof`, `sin_has_nonground_arithmetic`, `sin_has_number`
  and `sin_has_arith` (a number, an arithmetic symbol: they decide the fact
  `numarith`), and `have_number_eq` (a number and an equality literal).

The keys `strategies` (the cut level of the rows) and `arith` (auto, on, off)
are read before the input is parsed, with the schedule keys
(`Doc/AUTOMATIC_SCHEDULE.md`, section 6).

From these counts, `make_auto_guide()` computes the facts (`guide_facts`)
passed to `make_auto_runs()`, which writes the runs from the tables:

* `eq`: `1` iff `(sin_poseq_clause_count + sin_negeq_clause_count) > 0`.
* `ueq`: unit-equality problem gate (all clauses are unit equalities).
* `probsize`: `sin_clause_count` (gates SInE and large-theory slices).
* `qp1ok`, `qp2ok`, `qp3ok`: suppress `query_preference` variants when goal or
  goal+assumption clauses dominate the problem (> 2/3 of input clauses) or when
  axioms/assumptions are absent.

### Stage B: Portfolio Schedule Generation (`Reasoner/makeguide.c`)

`make_auto_guide()` writes the automatic schedule: five blocks of runs with the
limits 0.1, 1, 5, 25 and 125 s per run. The runs of each block come from the
tables of `Reasoner/schedule/` (`runs.tsv`, `order.tsv`, and `order_web.tsv`
for one process: the browser build and `-parallel` 0 or 1), chosen by the division (unit equality, equality,
no equality), the count of input clauses and facts of the analysis. `gen.py`
turns the tables into `Reasoner/schedule_tables.h`, which the build uses.
After the 1 s block come the block of propositional methods (`ground_block`,
see `Doc/GROUND_METHODS.md`) and, in a call of four processes or more, the
special block of helper processes (`special_block`). `Doc/AUTOMATIC_SCHEDULE.md`
describes the tables, the order of the rows and how to change them.

### Stage C: JSON to `glb` Mapping (`Reasoner/guide.c`)

For each strategy run in `"runs": [...]`, `rmain.c` initializes a fresh `glb`
via `wr_glb_init_simple()` (setting defaults in `Reasoner/glb.c`) and applies
the JSON object in `guide.c`. Note that a top-level strategy file must be a
JSON object (`{ "runs": [ ... ] }` or a single run object), not a bare JSON
array.

## 2. Clause Weighting, Multi-Queue Selection, and Endgame Mode

### Clause Weighting (`Reasoner/clmeta.c`)

`wr_calc_clause_weight(g, cl, &size, &depth, &length)` computes the integer
priority used to insert a clause into priority queues and to enforce
`max_weight` / `max_size` / `max_depth` discard limits:

* Walks each literal and term, accumulating symbol weights, variable penalties
  (`var_weight`, `repeat_var_weight`), term depth (`depth_penalty`), and
  clause-length factors.
* Evaluates equality orientation via `wr_order_eqterms()` when equality weight
  adjustments apply.
* Outputs `size`, `depth`, and `length` alongside the combined weight so the
  caller can check hard limits without re-walking the clause.

Keys that change the weight (`Doc/strategy_reference.md` has their details):

* `eq_side_weight` M: an equality atom weighs `w(=) + M*max + min`, with max
  and min the weights of its two sides (`Reasoner/clmeta.c`).
* `eq_rule_div` 4, 2 or 1: the divisor of the weight of an oriented positive
  unit equation (4, the default: two halvings; 2: one; 1: none; another value
  counts as 4).
* `conj_sym_weight` W (default 20): a symbol of a goal or assumption clause
  weighs `100/W` in place of 10 (`Reasoner/conjweight.c`). The answer
  predicate and equality are left out. A value of 10 or less turns it off.
* `deriv_depth_weight` W: W times the derivation depth is added to the pick
  weight only; the weight limits and the mean kept weight use the weight
  without it (`Reasoner/derive.c`). The depth is kept in bits 16 to 23 of the
  priority field of the history (`Reasoner/history.h`).

### Multi-Queue Clause Selection (`Reasoner/clstore.c`)

Passive clauses are partitioned into `g->clpick_queues`, a vector of 4
role-based queue blocks (`NROF_CLPICK_QUEUES == 4`, each 10 `gint`s):

| Block | Constant | Role |
| --- | --- | --- |
| 0 | `GOAL_ASSUMPTIONS_QUEUE_POS` (1) | Goal + assumptions combined |
| 1 | `GOAL_QUEUE_POS` (11) | Goal / from-goal clauses |
| 2 | `ASSUMPTIONS_QUEUE_POS` (21) | Assumptions |
| 3 | `AXIOMS_QUEUE_POS` (31) | Axioms / background clauses |

Selection order in `wr_genloop()` (`Reasoner/rgenloop.c`):

1. **Hyper queue first:** `wr_pick_from_hyper_queue()` drains `g->hyper_queue`
   (partial hyperresolution clauses) before consulting normal passive queues.
2. **Role-queue interleaving:** `wr_pick_from_clpick_queues()` cycles among the
   4 role blocks according to `CLPICK_THIS_QUEUE_RATIO` / `_COUNTER` (set from
   `query_preference` and related strategy flags).
3. **Age vs. weight interleaving inside each block:** Each block pairs a FIFO
   ordinary queue (`CLPICK_QUEUE_POS`, age order) with a bucketed priority
   queue (`CLPICK_PRIORQUEUE_POS`, weight order), controlled by
   `CLPICK_PRIORQUEUE_RATIO` / `_COUNTER` (`weight_select_ratio` /
   `pick_given_queue_ratio`).

### Time-Ratio Phases and Endgame Mode (`Reasoner/rgenloop.c`)

As `g->passed_ratio` (fraction of the current strategy run's time budget
elapsed) rises inside `wr_genloop()`, gkc progressively narrows clause
selection to hunt for short-clause contradictions before timeout:

| `passed_ratio` threshold | Automatic adjustment in `rgenloop.c` |
| --- | --- |
| `> 0.50` | A derived clause is kept only when its weight is below the mean weight of the kept clauses (`wr_derived_weight_check()` in `Reasoner/derive.c`). The loop also sets `g->pick_given_queue_ratio = 100`, but the role queues copied the ratio when they were made, and the function that reads the global value (`wr_pick_given_cl()`) is not called, so this setting has no effect on the picks. |
| `> 0.70` | Caps `g->res_shortarglen_limit = 2`. A derived clause is kept only when its weight is below half of the mean kept weight. |
| `> 0.85` | Caps `g->res_shortarglen_limit = 1`. |
| `> 0.90` | Enters `g->endgame_mode = 1`, sets `g->res_arglen_limit = 1`, skips non-unit given clauses (`wr_count_cl_nonans_atoms > 1`), skips `back_subsume` checks on given candidates and the forward subsumption of the picked clause, stores no paramodulation terms, turns `back_demod` off and sets `build_rewrite` to 0. No derived clause is kept. |

Be aware of this behavior when debugging runs near their `max_seconds` /
`max_dseconds` limit: a strategy that behaves differently in its final 10–50%
of runtime is likely crossing one of these `passed_ratio` thresholds.

## 3. Literal Selection, Term Ordering, and Completeness

### Literal Selection (`Reasoner/strat.c`)

`wr_calc_clause_resolvability(g, cl, allowall, hyperpartial)` determines which
literals of an active/given clause are eligible for resolution and
paramodulation:

* Returns a bitmask/selection status marking eligible literals according to the
  active strategy (`negative_pref`, `positive_pref`, `hardness_pref`, `unit`,
  `hyper`, `query_focus`, etc.).
* When hardness-based selection is active, `wr_calc_atom_hardness()` /
  `wr_calc_atom_hardness_aux()` scores each literal by polarity, depth, size,
  variable structure, and symbol occurrence frequency so the search selects
  restrictive literals first.
* The key `literal_selection` chooses one of several selection functions
  for the ordinary literals of a non-unit clause: `superposition`,
  `first_negative`, `smallest_negative`, `largest_negative`, `complex`,
  `complex_horn`, `avoid_positive_predicate`, `best_negative`, `lookahead`,
  `single_best`, `unique_max_or_complex` and `fewest_inferences`. Most follow
  selection functions of E. Without the key, or with `"default"`, the
  selection of the strategy applies. The table of the values is in
  `Doc/strategy_reference.md`.
* The automatic schedule has 19 table runs with `literal_selection`
  (`best_negative`, `complex_horn`, `first_negative`, `single_best` and
  `fewest_inferences`; the list is in `Doc/strategy_reference.md`). In the
  first held-out test the selectors reproduced 10 new proofs, 8 in FEQ and 2
  in FNE.

**How `literal_selection` acts.** The selection applies only when
`WR_USE_LITERAL_SELECTION(g)` holds (`Reasoner/glb.h`): the key is set, and the
run has no hyperresolution, no Inst-Gen and no shared knowledge base. Then
`wr_calc_clause_resolvability()` calls `wr_select_ordered_literals()`, which
fills the mask `g->tmp_resolvability_vec` (one entry per literal):

* An answer literal is never eligible; a special comparison literal always is.
* The negative selection functions choose one negative literal by
  `wr_selection_quality()`; `first_negative` takes the first one.
* Without a chosen negative, or with `best_negative`, the maximal literals are
  eligible (`wr_literal_maximal()`). `best_negative` keeps the best negative
  in their place when its quality is at least that of the worst maximal
  literal. `complex_horn` uses the maximal literals when the clause has a
  unique maximal head.
* `single_best` and `fewest_inferences` choose one literal of either sign
  (`wr_single_best_literal()`, `wr_fewest_literal()`). `fewest_inferences`
  counts the generating inferences of each literal with the active clauses
  (`wr_fewest_count()`): equality resolution, binary resolution and
  paramodulation in both directions. A count stops above the best count so
  far. `lookahead` estimates the partners of a negative literal from the
  lengths of the buckets of the resolution index
  (`wr_resolution_candidate_count()`).
* `unique_max_or_complex` (E's `SelectMaxLComplexAvoidPosPred`) keeps the
  maximal literals when the clause has no negative literal or at most one
  maximal literal. Otherwise it chooses one negative literal
  (`wr_unique_max_or_complex()`). It prefers, in this order: a maximal
  literal; a disequality of two variables; a ground literal; sides with a
  large difference of weight; and few positive literals of the same predicate
  in the clause.

**The order of literals.** `wr_literal_greater()` compares two literals. A
predicate atom is above an equation (as in iProver). Two predicate atoms
compare by the term ordering, and at equal atoms the negative literal is the
greater. Two equations compare by the multiset extension of the term ordering
on their sides; a disequation repeats both sides. `wr_term_cmp()` uses LPO
under `term_ordering` `"lpo"` and KBO otherwise.

**After unification.** A literal chosen as maximal before unification must
still be maximal for the instance. `wr_instance_literal_allowed()` checks this
under the bindings, and a selected negative stays eligible. In
`single_best` and `fewest_inferences` the chosen literal stays eligible.

### Equality Term Ordering (`Reasoner/order.c`)

`wr_order_eqterms(g, a, b, vb)` compares two sides of an equality (optionally
under current varbank bindings `vb`) and returns:

* `1` if `a > b` (orient left-to-right),
* `2` if `b > a` (orient right-to-left),
* `3` if neither is greater (not comparable, or equal).

The strategy key `term_ordering` selects the ordering
(`Doc/strategy_reference.md`):

* `"kbo"` (the default): the Knuth-Bendix ordering, `wr_kbo_cmp`. At equal
  weights and equal head symbols, the first pair of different arguments is
  compared by KBO itself.
* `"weight_lex"`: the ordering coded until 2026-11. At equal weights a
  lexicographic order without weights decides (`wr_order_eqterms_lex_order`):
  the record length, then the symbols, then the arguments by the same
  lexicographic order. It is not KBO.
* `"lpo"`: the lexicographic path ordering over the precedence of
  `term_precedence`, with the arguments compared from the left (as Vampire's
  LPO). Without `term_precedence`, `kbo_precedence` and `kbo_scheme`, its
  precedence is `"invfreqconstmin"`. A
  comparison stops after a recursion depth of 1000 or 50000 steps and then
  gives "neither side greater". Many runs of the automatic schedule use LPO
  with the precedence `arity` (key `lpo_auto`).

KBO and `weight_lex` share:

1. Variable/occurs-in checks (`wr_order_eqterms_occurs_in`) for a variable
   side: `X` is smaller than a term that contains it, else not comparable.
2. The weights: 10 for a variable (`EQ_ORDER_VAR_WEIGHT`), and
   `wr_order_eqterms_const_weight()` for a symbol or a constant: 10 with the
   equal weights (the default), else the weight of the table of
   `kbo_weights`.
   `wr_order_eqterms_weight_vars()` sums them and counts the variables in
   `xcountedvarlist` / `ycountedvarlist`; a term is greater only if it has
   every variable of the other term at least as often. A list that is full
   gives 3.
3. The precedence: fewer fields is smaller, then the larger `gint` is the
   smaller symbol (`wr_order_prec_cmp()` for KBO,
   `wr_order_eqterms_const_lex_smaller()` for constants).
   The keys `kbo_weights` and `kbo_precedence`, their short form
   `kbo_scheme`, and `term_precedence` select the weights and the precedence (E's schemes `invfreq` and `invfreqconstmin`, and `invfreqconjmax`,
   `unary_first`, `arity`, `freq`, `occurrence`): `wr_kbo_scheme_init()`
   builds a table indexed by the URI id at the start of a run, and
   `wr_order_eqterms_const_weight()` and `wr_order_prec_cmp()` read it.
   These keys act on the weights only under KBO. LPO uses only the
   precedence of these keys. Under `weight_lex` the keys have no effect.

**The data.** `wr_kbo_scheme_init()` runs at the start of each run, before
the first comparison (`Reasoner/rmain.c`). It counts the symbols of the clause
list of the run (after presaturation, and the list of `eq_unfold` and
`flatten_goal` when the run has one): the occurrences, the arity, the order of
the first occurrence, and whether the symbol occurs in a goal or assumption
clause. It sorts the symbols by the precedence scheme and fills
`g->kbo_symtab`, an array of `kbo_symcell` (a weight and a precedence) indexed
by the URI id of the symbol. A symbol that does not occur in the clause list
gets a precedence above all symbols that occur. A symbol outside the table
gets the weight `g->kbo_unseen_weight`. The table comes from
`wr_malloc` and is freed at the next call or by
`wr_glb_free_local_complex()`. With equal weights and the precedence
`fields_gint` (the default of KBO) no table is made. With a shared knowledge
base the keys are not used, since the ids of the KB come from another counter:
the run uses equal weights and `fields_gint`, and prints a line saying so
when printing is on.
LPO has no weights.

**The places of use.** `wr_order_eqterms()` decides:

* which side of a unit equation is the left side of a demodulator, when the
  equation is stored (`Reasoner/clmeta.c`, `Reasoner/clstore.c`);
* whether an instance of a demodulator may rewrite (`Reasoner/rewrite.c`) and
  whether a clause may back demodulate (`Reasoner/backdemod.c`);
* which sides paramodulation uses, from and into the given clause
  (`Reasoner/resolve.c`), before and after the unification.

The ordering does not show in a proof: a proof records the rewriting and
paramodulation steps that it allowed (`Doc/OUTPUT_FORMATS.md`).

**Limits.** LPO stops a comparison at a recursion depth of `LPO_MAX_DEPTH`
(1000) or after `LPO_MAX_STEPS` (50000) steps and gives "neither side
greater". A rewriting under LPO stops when the build buffer of a literal
passes `WR_DEMOD_WORDS_LPO` (2500000 words); the statistic
`stat_demod_lpo_cap` counts such literals. The count of variables in
`xcountedvarlist` and `ycountedvarlist` is limited; a full list gives 3.

**Builds.** The orderings and the literal selection have no code of their own
for the 32-bit and browser builds: the same functions and defaults apply.

The strategy key `order_selftest` tests the ordering on the cases
`ord(A,B,R)` of the input, for example `Test/ordering/o1_cases.p`. It checks
the stated results and the properties of a simplification ordering. Under KBO
and under LPO it compares the result with a second, direct implementation of
the definition.

**Developer caveats on `wr_order_eqterms`:**

* Do not assume completeness when combining aggressive equality
  restrictions (`prohibit_unordered_para`, `prohibit_deep_para`, `posunitpara`).
* The `query_focus` strategy sets the result 3 for every equation in the
  storing of paramodulation terms and in paramodulation from the given clause;
  paramodulation from the given clause computes the ordering again for each
  side. The key `sos_ordering` (`"full"`, `"none"`) changes this; the macros
  `WR_QF_FORCE3` and `WR_QF_NONE` (Reasoner/glb.h) mark the places.

### Complete vs. Incomplete Strategy Flags

GKC intentionally mixes fast **incomplete** heuristic strategies with
**complete** fallback strategies inside its portfolio. When modifying
strategies or building new portfolio slices, keep the completeness boundary
explicit:

| Strategy / flag | Completeness status | Why / practical rule |
| --- | --- | --- |
| `negative_pref` (without aggressive limits) | Complete for non-equality resolution; watch equality restrictions | Selects negative literals when present; standard workhorse for FOF/Horn. |
| `sos` (Set of Support) | Complete only when the non-SoS axioms are satisfiable (and equality axioms/orientations are not over-restricted) | Powerful for goal-directed search; always pair with a non-SoS run (`query_preference: 0`) in portfolios. |
| `unit` / `pure_unit` | **Incomplete** for general non-Horn FOF; complete for Horn/UEQ (subject to equality ordering) | Restricts resolution to unit partners; fast on Horn and UEQ. |
| `hyper` | Complete for positive hyperresolution in non-equality CNF; interacts subtly with equality | Generates positive clauses only; pair with binary resolution runs. |
| `positive_pref` | Complete for resolution in CNF, but often slower on typical Horn goals | Useful complementary diversity slice. |
| `query_focus` | **Incomplete** in general | Heavily biases search toward goal-derived clauses; great early slice, never sole fallback. |
| `prohibit_unordered_para` | **Incomplete** (especially with non-orientable equations such as commutativity/associativity) | Drops paramodulation from/into unoriented equations. The schedule tables have 54 such runs. Their rows stand mostly in the early blocks (138, 132 and 123 rows in blocks 1 to 3; 3 and 2 in blocks 4 and 5), always beside complete runs. For example, r134 stands in all five blocks of FEQ with fewer than 100 clauses. |
| `prohibit_deep_para` / `prohibit_nested_para` | **Incomplete** | Blocks paramodulation at deep subterm positions; fast heuristic filter only. |
| `posunitpara` | **Incomplete** for non-unit equality | Restricts paramodulation to positive unit equalities. |
| `max_size` / `max_depth` / `max_weight` caps | **Incomplete** | Prunes large derived clauses; keep uncapped runs in later portfolio tiers. |
| `sine` (axiom selection) | **Incomplete** (drops unselected axioms) | Essential for large theories: the fact `sineok` needs more than 50 input clauses, `sine_auto` applies from 50, and the sine value `{S}` is 5 from 500 clauses, else 2. Always pair with full-axiom fallback runs. |
| `rewrite: 0` | Preserves completeness (disables demodulation) | Valuable fallback when aggressive rewriting or non-KBO orientation stalls a proof. |

**Portfolio design rule:** Fast incomplete heuristics belong in early blocks.
The tables place a run where its test proofs were found (`Doc/AUTOMATIC_SCHEDULE.md`,
section 5); no code limits incomplete runs to some blocks. Later blocks must always
retain unrestricted, complete configurations (no `max_depth`/`max_size` caps,
no `prohibit_unordered_para`/`prohibit_deep_para`, `query_preference: 0`, and
at least one `rewrite: 0` fallback for equality).

## 4. Checklist for Adding a New Strategy Heuristic or Portfolio Slice

1. **Add control fields:** Declare the flag/parameter in `glb` (`Reasoner/glb.h`)
   and initialize a safe backward-compatible default in `wr_glb_init_simple()`
   (`Reasoner/glb.c`).
2. **Parse from JSON:** Wire the JSON key in `Reasoner/guide.c` and document it
   in `Doc/strategy_reference.md` if user-facing.
3. **Wire into search:** Apply the heuristic in the narrowest owning module
   (`clmeta.c` for weights, `clstore.c` for queues, `strat.c` for literal
   selection / ordering, `resolve.c` / `rewrite.c` for inference filtering,
   `rgenloop.c` for loop phases).
4. **Verify in isolation first:** Test with `-parallel 0` and an explicit
   single-run `-strategy` JSON file before changing the schedule tables.
5. **Respect completeness and time budgets in the schedule tables**
   (`Reasoner/schedule/`, `Doc/AUTOMATIC_SCHEDULE.md` section 7):
   * Restrict problem-specific rows with the conditions of `order.tsv` (facts
     such as `eqpre_feq`, `sineok`, `probsize>=N`; recipes 7.2 and 7.4), so
     that irrelevant strategies do not waste time.
   * Keep complete runs in every block, so that an incomplete run (`unit`,
     `prohibit_unordered_para`, `max_depth`, ...) is never the only kind of
     run of a late block.
   * Verify `make_auto_guide()` buffer capacity in `Reasoner/analyze.c` if the
     emitted JSON string grows substantially.
   * One process (the browser build, `-parallel` 0 or 1) uses the lists of
     `order_web.tsv`, written by `single.py`. The browser build uses the key
     `strategies` `strong` by default and has no prop block and no special
     block.
6. **Check hot-path cost:** Ensure the new heuristic does not introduce
   `malloc()`, string decoding, or redundant term walks inside inner loops
   (see `Doc/PERFORMANCE_AND_PARALLELISM.md`).
