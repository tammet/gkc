# Indexes, Unit Cuts and Demodulation

This document describes how gkc finds the clauses that simplify a new clause:
the unit cuts, the strong cut, the double cut, unit subsumption, forward
subsumption, forward and backward demodulation and unit propagation, with the
indexes behind them. For each mechanism it gives the data structures, the
functions and the place in the given-clause loop where they are called, the
conditions and limits, the keys, the step in a proof, and the checks and
tests. The keys are described in `Doc/strategy_reference.md`; the matching
operations are in `Doc/TERM_MATCHING.md`; the order of the steps of the loop
is in `Doc/SEARCH_AND_DERIVATION_PIPELINE.md`.

## 1. The indexes

| Index | `glb` field | File | Holds | Used by |
| --- | --- | --- | --- | --- |
| Atom hash lists | `hash_pos_atoms`, `hash_neg_atoms`, `hash_para_terms`, ... | `Reasoner/clstore.c`, `Reasoner/hash.c` | the literals and terms of the active clauses, by the hashes of their first symbols | resolution, paramodulation, the lists of the strong cut |
| Unit tables | `hash_pos_groundunits`, `hash_neg_groundunits` and the `active` pair | `Reasoner/subsume.c`, `Reasoner/hash.c` | all kept unit clauses, ground and non-ground, by the hash of their atom (the `active` pair: the active ground units) | the cut and subsumption by an equal unit |
| Double hash | `hash_pos_grounddoubles`, `hash_neg_grounddoubles`, `hash_doublepairs`, `hash_doublepreds` | `Reasoner/simp.c`, `Reasoner/cutindex.c` | two-literal clauses | the double cut |
| Unit trees | `ucm_pos`, `ucm_neg` | `Reasoner/termindex.c`, used in `Reasoner/subsume.c` | one perfect discrimination tree of unit atoms per sign | the cut and subsumption by a more general unit |
| Demodulator trees | `dmi_index`, `dmu_index` | `Reasoner/termindex.c`, used in `Reasoner/rewrite.c` | the greater sides of the oriented unit equations (`dmi_index`); both sides of the unorientable ones (`dmu_index`) | forward demodulation |
| Strong cut index | `sci_index` | `Reasoner/cutindex.c` | unit clauses, in two trees | the strong cut |
| Forward subsumption index | `fsi_index` | `Reasoner/subsume.c` | the clauses of `clactivesubsume`, one literal each | the subsumption of the picked clause |
| Back demodulation index | `bd_index` | `Reasoner/backdemod.c` | the subterms of the active clauses, by their shapes | backward demodulation |
| Unit propagation tables | `up_index` | `Reasoner/propagate.c` | the literals of the clauses in the queues | unit propagation |
| Unit-resulting resolution index | `urr_index[2][2]` (unit or nucleus, then the sign) | `Reasoner/resolve.c` | the literals of the active units and nuclei, by the hashes of the prefixes of their atoms, one key range per prefix length (`URR_BUCKETS` 16381) | unit-resulting resolution |
| Variable sides of equations | `hash_eq_varsides` | `Reasoner/clstore.c` | one list of the variable sides of the active positive equations | paramodulation from a variable side |

The trees, the strong cut index, the forward subsumption index and the pair
table of the double cut are built only in 64-bit builds (section 11). The
trees, the strong cut index, the forward subsumption index, the back
demodulation index and the unit propagation tables are `NULL` until their
first insert. The pair table is allocated when the run starts, with
`wr_vec_new_zero()` (`wr_malloc`), and its nodes too. The others live in the
process heap (`sys_malloc`), and `wr_glb_free_shared_complex()`
(`Reasoner/glb.c`) frees them at the end of a run. The trees, the strong cut
index, the forward subsumption index and the double cut tables are not filled
while a shared knowledge base is built (`g->inkb`), since a heap pointer is
not valid in another process. The back demodulation index and the unit
propagation tables skip the clauses of an attached knowledge base.

**The unit-resulting resolution index** is filled when a clause becomes active
(`wr_urr_index_clause()`) and `unit_resulting_resolution` is on. It is off
with `hyper`, with `instgen` 2 or more, with a knowledge base, and in an
AVATAR run unless `avatar_simp` has bit 4. A nucleus
has 2 to `urr_width` literals (default 16, at most 256).

**The variable sides** (`wr_cl_store_varside()`): a side `X` of an active
positive equation `X = t` (X not in t) or `X = Y` is filed only when the
ordering cannot orient the equation, and not when `X` occurs in another
literal of the clause. The counters are
`stat_varside_filed` and `stat_varside_skip_lit`. No key turns this on or off.

## 2. The perfect discrimination tree

`Reasoner/termindex.c` is a perfect discrimination tree of terms. It answers one question: which stored terms are
equal to a query term or more general than it, and with which substitution.

### The path of a term

The path of a stored term is the sequence of its symbols in preorder:

* a record gives the symbol "record of n elements" (`TI_REC(n)`, the number n
  shifted left by 3, so its low bits are 000, which no constant has), then its
  elements, the function symbol first;
* a constant is its own encoded `gint`, compared as an integer. No hash is
  computed. This is the rule of `wr_equal_term()` for the 64-bit builds
  (`Doc/DATA_REPRESENTATION.md`);
* a variable gives the symbol "slot k". The variables of a stored term are
  numbered 0, 1, 2, ... in the order of their first occurrence, so the
  variants of a term share one path. Slot k is variable k of the variable bank
  of the tree, `TREE_VARBANK` (bank 5), which no clause uses.

The tree is full: every symbol is a node, and no path is cut at a depth.

### The data structures

A tree (`ti_index`) keeps its nodes, entries and lists in arrays of the process
heap. They refer to each other by `int32_t` index, not by pointer, and each
array doubles with `sys_realloc` when it is full. The first sizes are 1024
nodes, 256 extensions, 64 skip-list nodes and 512 entries.

* `ti_node` (32 bytes): the symbol of the node (`tok`), the greatest rank
  below it (`maxe`; the rank is the entry number, unless the caller gives a
  rank with `ti_insert_ranked()`), the first slot child (`vchild`) and the next slot
  child of its parent (`vsib`), the first entry (`entries`), the first child
  with a record or constant symbol (`child`), and an extension (`ext`).
  Most inner nodes have one child; the comment of the file gives 83 to 95 %.
* `ti_xnode`: the extension of a node with two or more children of a record or
  constant symbol. It holds the count, the children 2 to `TI_INLINE` (6) in an
  array, and from then on a skip list sorted by symbol (`ti_slnode`,
  `TI_SL_LEVELS` 12 levels).
* The slot children of a node are in their own list. A path has few of them:
  one for each slot it can bind or repeat. `TI_MAXSLOTS` is the size of a
  variable bank (`NROF_VARSINBANK`, 1000).
* `ti_entry`: the payload of the caller (a clause, a hash node or an entry
  number), the next older entry at the same leaf, a rank, and a second
  payload (`aux`; the demodulator tree keeps the right side there).

The compressed form (`tree_compress` 1, the default in a 64-bit build) is a
radix tree. A node also holds a prefix: the run of symbols that
every term below it has after the symbol of the node. The prefix is a start
(`npfx`) and a length (`nplen`) in a pool of symbols (`ptok`, with `pslot` 1
for a slot symbol). An insert follows the symbols through the prefixes. At the
first symbol that differs from a prefix it splits the node, and the rest of
the term becomes the prefix of a new leaf. The strong cut index uses the plain
form.

The tree has no removal. A caller that removes a clause leaves its entry in the
tree, and the accept function of a lookup skips it (section 3).

### The functions

| Function | What it does |
| --- | --- |
| `ti_new(cells, compress)` | a new tree; `cells` is the first cell of the tree bank |
| `ti_insert(g, x, term, payload, aux)` | files a term; its rank is its insert number |
| `ti_insert_ranked(..., rank)` | files a term with a rank of the caller |
| `ti_preorder(g, x, term)` | copies the symbols of a query term in preorder into an array, with the subterm at each symbol and the end of each subterm (the skip array) |
| `ti_match_first(...)`, `ti_match_first_term(g, x, term, swapped, accept, &payload)` | the first accepted entry that matches; the `_term` form reads the query term itself and makes no array, and with `swapped` reads an equation with its two sides swapped |
| `ti_match_best(...)`, `ti_match_best_ext(...)` | the accepted entry with the highest rank that matches, with its substitution; the `_ext` form takes the arrays of the caller and starts at a subterm |
| `ti_match_all(g, x, start, end, visit, ctx)` | calls `visit` for each match |
| `ti_candidates(g, x, start, end, unify, visit, ctx)` | the entries that can unify with the query (a filter: the walk binds nothing) |
| `ti_term_vars()`, `ti_rename_copy()` | rename a term of an entry (a right side) to the slots of the tree |
| `ti_failed(x)` | 1 after a failed allocation, or after a stored term with more than `TI_MAXSLOTS` (1000) variables |
| `ti_stats(x, &s)` | nodes, entries, bytes, steps of the walks |
| `ti_free(x)` | frees the tree |

The walk binds and clears the variables of the tree. At the first occurrence
of slot k on the path it binds slot k to the query subterm, with `SETVAR`, so
the variable stack holds it. At a later occurrence it compares the bound term
with the query subterm (`wr_equal_term()`). On backtracking it clears the top
of the stack back to the position at the node
(`wr_clear_varstack_topslice()`). The bindings below, such as the unifier of
the parents of a derived clause, stay. A variable of the query term is a
constant for the walk: only a slot child can take it. A node keeps the
greatest rank below it, so the walk for the entry with the highest rank skips
the subtrees whose greatest rank is not higher than the best rank found.

### Failures and conditions

A failed allocation sets the `failed` flag of the tree. The caller then frees
the tree and sets its `glb` field to `(void*)1`. From then on the lists answer
for the rest of the run. For the demodulator tree and the strong cut index,
the answers stay the same. The unit tables find only equal units, so the cut
by a more general unit stops. No list holds the unorientable equations, so
their rewriting stops. The trees need the default
settings `unify_samelen` 1 and `unify_maxuseterms` 0. With other values a
caller does not build them: the unit trees record the stop reason 3 in
`stat_ucm_stopped`, and the reason 1 is a failed allocation.

## 3. Unit cuts and unit subsumption

A unit cut removes a literal of a clause when a stored unit of the other sign
is equal to it or more general: the unit `p(X,a)` cuts `-p(b,a)`. Unit
subsumption drops a clause when a stored unit of the same sign is equal to
one of its literals or more general. The unit is a parent of the step.

**The unit tables** find an equal unit. They hash the atom with
`wr_lit_hash_unit()`; with `unit_variant_hash` 1 the variables are numbered
per literal, so that a variant also has the same hash.

**The unit trees** find a more general unit. `ucm_pos` holds the positive
units, `ucm_neg` the negative ones. An equation is looked up a second time
with its two sides read in the other order (`ti_match_first_term()` with
`swapped` 1). The check build `GKC_UCM_WALK_CHECK` copies the swapped
equation into `ucm_scratch`.

* *Filing* (`wr_ucm_insert()`). With `unit_tree_units` 2 (the default) a unit
  is filed when its clause becomes active (`wr_add_cl_to_active_unithash()`
  in `Reasoner/rgenloop.c`). With 1 every kept unit is filed
  (`wr_add_cl_to_unithash_h()` in `Reasoner/derive.c`); a passive unit then
  also cuts. A unit is filed only when one of `unit_cut_match`,
  `unit_subsume_match` and `pick_full_simplify` is on.
* *Lookup of a derived clause* (`wr_derived_cl_cut_and_subsume()`, in
  `Reasoner/subsume.c`). With `unit_cut_match` 1 (the default in a 64-bit
  build) the unit tables are asked first and the tree finds what they miss.
  With 2 the tree is asked in place of the tables; the tables of an attached
  knowledge base are still asked. Subsumption by the tree needs
  `unit_subsume_match` and `forward_subsume_derived`; `unit_subsume_match` 2
  asks the tree in place of the tables, as `unit_cut_match` 2.
* *Lookup of the picked clause* (`wr_atom_cut_and_subsume()` through
  `wr_ucm_pick()`). The values 1 and 2 of `unit_cut_match` and
  `unit_subsume_match` apply also here: with 1 the tree is asked after the
  tables. The picked clause is itself in its tree when it is a unit, so the
  lookup leaves it out (`ucm_pick_self`).
* *The lookup* (`wr_ucm_find()`) calls `ti_match_first_term()`, and for an
  equality literal without a match once more with the sides swapped. The
  accept function `wr_ucm_accept()` skips the picked clause itself, a clause
  removed by back demodulation (`WR_BD_DEAD()`), and with `avatar` a unit
  whose split assertions do not allow it.

**The picked clause in full** (`pick_full_simplify` 1, the default in a 64-bit
build). The picked clause is rewritten and cut by the unit tables and the
trees. After the first pass the simplification repeats until the clause does
not change, at most 8 more times (`Reasoner/rgenloop.c`); `stat_pick_rounds`
counts the repeats. A picked fact clause whose atom a stored negative
unit covers gives the empty clause at once (`wr_pick_fact_cut()` in
`Reasoner/simp.c`). The rewriting of the pick has the limits of section 7.

**The statistics** (print level 13 and up): `stat_ucm_inserted`,
`stat_ucm_lookups`, `stat_ucm_cut`, `stat_ucm_pick_cut`, `stat_usm_subsumed`,
`stat_usm_pick_subsumed` and `stat_ucm_stopped`.

**What the defaults give.** The unit cut by matching (`unit_cut_match` 1),
the full simplification of the pick and the trees of active units became the
default on 2 December 2026. In the test run of that day on 385 CASC-J13
problems (60 s, 4 cores), FEQ went from 71 to 74 proofs of 131 problems with
no loss, FNE stayed at 35 and UEQ went from 75 to 74 (+1/−2). On a set of
problems that both defaults prove, chosen to compare speed, the old default
needed 1.31 times the CPU time of the new one in FEQ, 1.98 times in FNE and
1.01 times in UEQ. `unit_cut_match` 2 and `unit_subsume_match` 1 lost proofs in the same
tests, so they are not defaults.

**The proof.** A cut is a `simp` step (TPTP: `inference(simplify,...)`) with
the cut clause and the units as parents. In this example the non-ground unit
`p(X,a)` cuts the literal `-p(b,a)` of the picked clause, and
`stat_ucm_pick_cut` is 1:

```
cnf(c1, axiom, p(X,a)).
cnf(c2, axiom, ~p(b,a) | r(b)).
cnf(c3, negated_conjecture, ~r(b)).
```

```
proof:
 1: [in,c2] -p(b,a) | r(b).
 2: [in,c1] p(X,a).
 3: [in,c3] -r(b).
 4: [simp, 1, 2, 3] false
```

## 4. Forward subsumption of the picked clause

`wr_given_cl_subsumed()` (`Reasoner/subsume.c`) tests whether an active clause
subsumes the picked clause. The active clauses are in `clactivesubsume`, six
`gint`s each: the five of the clause metablock and the offset of the clause.
Without an index the test walks this list.

The forward subsumption index (`fsi_index`, 64-bit builds, no key) files each
clause of `clactivesubsume` once, under one of its literals: the literal whose
predicate and sign are the rarest among all literals of the clauses filed
so far
(`wr_fsi_insert()`, called where the clause enters `clactivesubsume` in
`Reasoner/rgenloop.c`). The key is the predicate, the sign and the top symbols
of the first two arguments; a variable or a number at an argument of the
filed literal is a wildcard (`FSI_WILD`). The picked clause probes, for each of
its literals, the keys with its own symbols and with wildcards, and for an
equality both orders of the arguments (`wr_fsi_subsumed()`). A clause C
subsumes D only if each literal of C, under the substitution, equals a literal
of D, so every subsumer is under a probed key. The candidates get the same
metablock test and full test (`wr_subsume_cl()`) as the walk, so the answer is
the same; only the order of the tests differs. A stamp per entry keeps a
clause from being tested twice in one call. The clauses of an attached
knowledge base are still found by the walk of its own list.

## 5. The strong cut

The strong cut (`use_strong_unit_cutoff`) removes a literal of a derived
clause when a stored unit of the other sign matches it. When the clause has at
most one literal with variables, unification is enough. It runs after the unit
cut in `wr_derived_cl_strong_cut()` (`Reasoner/subsume.c`). It is on with the
key `strong_cut` 1. Without the key it is on in the runs with `max_seconds`
under 2 or `max_dseconds` under 20, the short runs of the automatic schedule
(`Reasoner/guide.c`).

The units are found in the lists of `hash_pos_units` and `hash_neg_units`
(`wr_cl_store_res_units()` in `Reasoner/clstore.c`), and with `strong_cut` 1
also in the strong cut index (`wr_sci_insert()`). The index has two trees of
the plain form, one per sign, and an array of entries (`wr_sci_entry`: atom,
clause, order). The lists test the units with a shorter hash prefix first and
the newest first. The rank of an entry gives the same order
(`((3-preflen)<<28)+e`), so the tree finds the unit that the lists would find:

* matching: `ti_match_best()` gives the first unit of the lists that matches;
* unification: `ti_candidates()` gives the candidates, which are sorted in the
  order of the lists and tested with `wr_unify_term()`.

When the caller has bindings on the variable stack (the unifier of the
parents), the lists test their first unit under these bindings and clear the
stack. The index does the same: it tests that unit first and leaves it out of
its walk (`skipatom`, `skipcl`). A unit removed by back demodulation is
skipped. More than 2^28 entries count as a failure (`SCI_RANKMAX`). The
statistics are `stat_sci_match_lookups`, `stat_sci_match_found`,
`stat_sci_unify_lookups`, `stat_sci_unify_cands`, `stat_sci_unify_tests` and
`stat_sci_unify_ok`. The proof shows a strong cut as a cut: the unit is a
parent of the step.

## 6. The double cut

A stored two-literal clause `~A | B` removes `A` from a clause `A | B | R`: the
resolvent `B | R` subsumes the clause.

* **The legacy check** (no key; with `avatar` only when `avatar_simp` has
  bit 2). The picked clause is checked in
  `wr_simplify_cl()` against `hash_pos_grounddoubles` and
  `hash_neg_grounddoubles` (`wr_atom_doublecut()`), and a resolvent in
  `wr_simplify_doublecut_cl()` (`Reasoner/simp.c`). The lookup uses the
  rewritten atom and verifies it against the old clause. In a 64-bit build a
  pair table (`hash_doublepairs`, `Reasoner/subsume.c`) gives the candidates:
  a binary `{P, Q}` has the two keys `(P, Q)` and `(Q, P)`, and the
  candidates are confirmed by `wr_atom_doublecut_aux()` in the order of their
  filing, so the same binary is found as by a walk of the buckets. The table
  is used only for a clause of at most `DOUBLEPAIR_MAXLEN` (16) literals, and
  only when the bucket of the other sign has more than 2 entries per literal
  probed (`DOUBLEPAIR_MINENTRIES`); with more than `DOUBLEPAIR_MAXCAND` (64)
  candidates the lookup walks the bucket. On the problems of that speed
  comparison the share of the double cut in the CPU cycles fell from 12.0% to
  0.92% with the table.
* **`double_cut_exact`** (a mask, default 0). Bit 1: after the rewriting,
  calculation and unit cuts of a picked clause, its literals as they stand now
  are checked (`wr_dc_current_cut()` in `Reasoner/cutindex.c`), one cut per
  pass; a picked binary changed at the same length is filed again in its new
  form. Bit 2: the double cut of a resolvent compares the atoms without the
  literal metadata, which is still that of the parents until the clause is
  kept.
* **`double_cut_pick_match`** (default 0). When the exact cut misses, a binary
  also cuts when one substitution of its variables makes its two literals
  equal to two literals of the picked clause: with 1 only when the
  substitution maps the variables one to one (a variant), with 2 for any
  match. The binaries are found in `hash_doublepreds`, keyed by the predicate,
  the sign and the top symbols of the first `DCM_NARGS` (2) arguments of both
  literals; a variable argument of a binary is filed as 0 (any symbol). A
  lookup tries, at each argument place, the top symbol and 0. The variables of
  the target clause are constants for the matcher, which keeps the bindings in
  a local array of at most `DCM_MAXVARS` (64) variables. The cut literal and
  the other literal are tried in clause order. For each such pair, the binary
  filed first is taken. A walk of all binaries in filing order takes the same
  binary for that pair.

The counters `stat_dc_pick_probes`, `stat_dc_pick_cands`,
`stat_dc_pick_exact`, `stat_dc_pick_variant`, `stat_dc_pick_instance`,
`stat_dc_derived` and `stat_dc_filed_rewritten` are printed when one of the
two keys is on. The proof shows a double cut as a `simp` step with the binary
as a parent. In `Test/doublecut/d4_instance_unsat.p` with
`double_cut_pick_match` 2, the binary `-p(X0) | q(X0)` cuts `p(a)`:

```
 1: [in,t] q(a) | p(a) | $pr(s).
 2: [in,c] -p(X0) | q(X0).
 3: [simp, 1, 2] q(a) | $pr(s).
```

## 7. Forward demodulation

An oriented unit equation `l = r` (with `l > r` in the term ordering) rewrites
the instances of `l`. The equations are stored in the list
`hash_rewrite_terms` (`wr_cl_store_term_rewriter()` in `Reasoner/clstore.c`)
and, in a 64-bit build, in the demodulator tree `dmi_index`
(`wr_dmi_insert()`, `Reasoner/rewrite.c`).

* **The tree** holds the greater side `l`. The entry keeps a copy of `r` with
  its variables renamed to the slots of `l` (`ti_rename_copy()`), so the walk
  gives the right side with the substitution at once. A right side with a
  variable that is not in `l` is not filed (`stat_dmi_rhs_not_filed`); the
  ordering never orients such an equation.
* **The lookup** `wr_dmi_best()` gives the newest demodulator that the accept
  function allows (`wr_dmi_accept()`: not removed, and with `gj_top_check`
  the test of ground joinability at the top). It sets the bindings on the
  variable stack, and the caller builds the right side.
* **The normal form** of a term (`wr_demod_norm()`) is made in one pass over
  the preorder array of the term: the arguments first, then the top
  (`ti_match_best_ext()` at each subterm). A right side is normalized again,
  nested at most `WR_DEMOD_MAX_DEPTH` (512) deep.
* **Unorientable equations** (`demod_unoriented`, default 0; also used by
  `ground_join`). Both sides of an equation that the ordering does not orient
  are filed in a second tree, `dmu_index` (`wr_dmu_insert()`). An entry
  rewrites a term only when the instance is oriented (`wr_dmu_accept()`). A
  renaming is not accepted, except in the tests of ground joinability.

**Where.** The picked clause is rewritten in `wr_simplify_cl()`. With
`demod_derived` 1 (the default) every derived clause is rewritten right after
its half-built form is made and before the unit cuts (`wr_demod_halfbuilt()`
and `wr_demod_derived()` in `Reasoner/derive.c` and `Reasoner/rewrite.c`);
then `wr_demod_repair()` merges repeated literals and drops a tautology. A
partial hyperresolution clause is not rewritten. With `demod_source` 1 (the
default) a unit equation becomes a demodulator when its clause becomes
active; with 2 already when it is kept (`wr_demod_file_kept()`). With 2 a
picked unit equation is already a demodulator, so it does not rewrite itself
at the pick (`g->rewrite_self`).

**Limits.** A literal gets at most `WR_DEMOD_RW_LIMIT` (10000) rewrites, and
under LPO at most `WR_DEMOD_WORDS_LPO` (2.5 million) words of the build buffer.
At the limit of rewrites the clause is kept as far as it was rewritten; at the
LPO word limit the picked clause is kept as it was. A full buffer during the
rewriting of a pick is no allocation error: the picked clause is kept as it
was. A run with a time limit tests the clock during the rewriting by work
(`Reasoner/rewrite.h`): inside one rewriting after every 4096 rewrites
(`WR_TIME_STEP_REWRITES`) or 1,000,000 words of the buffer
(`WR_TIME_STEP_WORDS`), and over many rewritings after 4,000,000 units of
work (`WR_TIME_STEP_WORK`).

**The proof.** The demodulators are parents of the `simp` step, after the
clause they rewrite; a derived clause lists them after its other parents.
In this example (`-parallel 0`) step 5 rewrites `q(f(a))` with the equation 3
and the definition 4 of the goal constant:

```
cnf(c1, axiom, f(X)=g(X)).
cnf(c2, axiom, p(X) | ~q(X)).
cnf(c3, axiom, q(f(a))).
cnf(c4, negated_conjecture, ~p(g(a))).
```

```
 2: [in,c3] q(f(a)).
 3: [in,c1] =(f(X),g(X)).
 4: [goaldef] =(g(a),$gf0).
 5: [simp, 2, 3, 4] q($gf0).
```

## 8. Backward demodulation

With `back_demod` 1, a picked positive unit equation with an oriented side
rewrites the active clauses that contain an instance of its greater side
(`wr_back_demod_given()` in `Reasoner/backdemod.c`). With 2 an unorientable
equation does the same, for the instances that its instance orients. The step
runs after the activation of the picked clause and before its inferences, and
not in the end game, not with the counting of `fewest_inferences` and not for
a partial hyperresolution clause. The unit equality schedule turns it on
through `back_demod_auto` (default 1): its runs get `back_demod` 1, and a
backup block has the same runs with `back_demod` 0. At 60 s on one core this
raised the proofs of CASC-J13 UEQ from 159 to 173 (+17/−3) and of CASC-30 UEQ
from 145 to 158 (+14/−1).

**The index** (`bd_index`, filled by `wr_bdi_insert()` when a clause becomes
active). Every non-variable subterm at depth 1 or more of a literal (at most
depth 2 with `prohibit_deep_para`) is filed in a bucket for each shape it has:

| Shape | Term | Key |
| --- | --- | --- |
| `KG` | a ground term | the hash of the whole term |
| `Keq` | `f(t1,t2,...)` with `t1` and `t2` equal | `(f, arity)` |
| `K12` | `f(t1,t2,...)` with `t1` and `t2` not variables | `(f, arity, top(t1), top(t2))` |
| `K1` | `f(t1,...)` with `t1` not a variable | `(f, arity, top(t1))` |
| `K2` | `f(t1,t2,...)` with `t2` not a variable | `(f, arity, top(t2))` |
| `K0` | `f(...)` | `(f, arity)` |

A number is a wildcard (`bdi_isnumber()`). In a 32-bit build a number can
have more than one encoding. An
entry of a bucket is a clause with the largest size, depth and number of
non-variable positions of its terms in the bucket. If `l` matches `t`, every
shape of `l` is a shape of `t` with the same key, and `t` is not smaller than
`l` in the three measures. A query walks one bucket, the shortest of the
shapes of `l`. A clause also has three 64-bit masks: its symbols, its edges
(symbol, argument, top of the argument) and its paths of two edges. A clause
whose masks miss a bit of `l` is skipped. The entries of removed clauses are
dropped from a bucket when a query meets them. A failed allocation sets the
`failed` flag of the index, and back demodulation stops for the run.

**The step.** For each candidate clause, `bd_walk_clause()` visits its terms
in the order of the paramodulation index and matches `l` against them
(`wr_match_term()`). The first instance that passes the tests is rewritten
(`bd_rewrite()`): the clause is marked removed (`wr_bd_mark()`, a set of the
history values in `bd_set`), and its rewritten form is derived by
`wr_process_paramodulate_result()` with `demod_derived` on. The rewritten form
goes to a queue of its own (`wr_bd_queue_push()`) and is picked before the
other queues. The removal stays when the rewritten form was kept, redundant
(a tautology, a true literal, subsumed) or a proof. While the rewritten form
is processed, `g->bd_open` is 1, and the form follows its own rules:

* The soft limits do not drop it: no keep weight limit, no queue limit, no
  `queue_weight_limit` or `queue_weight_bound`, no early weight drop and no
  literal selection. Only the hard depth and size limits
  (`HARD_DEPTH_LIMIT`, `HARD_SIZE_LIMIT`), a full buffer and the time limit
  undo the removal (`wr_bd_unmark()`).
* It is cut and subsumed only by active units: the tables
  `hash_pos_active_groundunits` and `hash_neg_active_groundunits`, and the
  unit trees only when they hold the active units (`unit_tree_units` 2).
* The strong cut, `avatar_split_keep` and `clause_split` 2 are skipped.
* A goal rewritten to `s != s` gives a proof at once. A removed clause
is skipped by the pick, the inferences and the lookups of the other indexes
(`WR_BD_DEAD()`).

The statistics are `stat_bd_*`: the demodulators, the candidates, the matches,
the removed and restored clauses with the reasons, and the proofs.

**The proof.** The rewritten form is a paramodulation step: `=` in the plain
and JSON forms, `inference(paramodulation,...)` in TPTP. In
`Test/demod/backdemod_goal.p` (`back_demod` 1, `-parallel 0`), the unit
`a = b` rewrites the active goal clause:

```
 3: [simp, 1, 2] =(a,b).
 4: [in,c1] -=(f(a),f(b)).
 5: [=, 3, 4.0.2] false
```

## 9. Unit propagation

With `unit_propagate` (1: two-literal clauses, 2: all clauses) or
`unit_backsubsume`, the tables `up_index` (`Reasoner/propagate.c`) file the
literals of the clauses of two or more literals that enter the queues and of
the active copies of the picked clauses, under the hash of the unit tables. A
kept unit goes into a pending list. Before each pick, `wr_up_run()` takes the
pending units and walks the filed literals with the same hash:

* a literal of the other sign that is equal to the unit is cut: gkc derives
  the clause without it (`wr_up_derive_shorter()`, a resolution step in the
  proof) and makes the longer clause unusable;
* with `unit_backsubsume`, a literal of the same sign that is equal to the
  unit makes its clause unusable.

An unusable clause is in a set of the tables: the pick and the inference loops
skip it, and the pick takes its shorter clause in its place. No record is
written, so a clause of an attached knowledge base is never changed.

## 10. Ground joinability

With `ground_join` 1, a picked positive unit equation whose two sides join in
every order of its variables is dropped; with 2 also a derived one
(`Reasoner/gjoin.c`, `Doc/GROUND_METHODS.md`). The test uses the demodulator
trees.

## 11. The keys together, and the builds without trees

| Key | 64-bit default | 32-bit and browser build |
| --- | --- | --- |
| `unit_cut_match` | 1: the unit tables, then the trees | 0: the tables only |
| `unit_tree_units` | 2: the active units | 1 (no trees) |
| `pick_full_simplify` | 1 | 0: the pick is rewritten and cut once, by equal units |
| `tree_compress` | 1 | 0 |
| `demod_derived` | 1 | not compiled: only the picked clause is rewritten |
| forward subsumption index, pair table of the double cut | built | the lists |
| strong cut index | built with `strong_cut` 1 | the lists |

A 64-bit build with `-DGKC_NO_TERM_INDEX`, `-DGKC_NO_DEMOD_INDEX` or
`-DGKC_NO_SCUT_INDEX` keeps the 32-bit behaviour for its part. In a 64-bit
build, the keys `unit_cut_match` 0, `unit_tree_units` 1,
`pick_full_simplify` 0 and `tree_compress` 0 give the defaults of before
December 2026.

`pick_full_simplify` fills the unit trees itself, so it needs no
`unit_cut_match`. `unit_subsume_match` needs `forward_subsume_derived` for the
derived clauses. With `double_cut_exact` bit 1 or `double_cut_pick_match`,
`wr_dc_current_cut()` checks the current literals of the picked clause: the
exact check first, and only when the pick changed the clause (an unchanged
clause had the legacy check on the same literals), then the matching check
with `double_cut_pick_match`. `back_demod` forces
`demod_derived` on for the rewritten forms.

## 12. The steps in a proof

| Mechanism | Plain and JSON | TPTP | Parents |
| --- | --- | --- | --- |
| unit cut, strong cut, double cut, demodulation of a picked clause | `simp` | `inference(simplify,...)` | the clause, then the units, binaries and demodulators |
| cuts and demodulation of a derived clause | the step of the inference (`mp`, `=`, `merge`) | its inference with `then_simplify` | the parents, then the cutters and demodulators |
| backward demodulation | `=` | `inference(paramodulation,...)` | the unit equation and the rewritten clause |
| unit propagation | `mp` | `inference(resolution,...)` | the unit and the clause |

`Doc/OUTPUT_FORMATS.md` describes the three forms.

## 13. Checks and tests

The trees, the strong cut index and the double cut by `hash_doublepreds` have
check builds (add `-DNAME` to the compiler call). A check build compares the
answers with a plain method and prints the counts at the end
(`Doc/DEVELOPMENT_GUIDE.md`). The forward subsumption index, the pair table,
the back demodulation index and the unit propagation tables have no check
build:

* `GKC_TI_TWIN_CHECK`: each tree is kept in both forms, compressed and plain,
  and the lookups of `ti_match_best()` and `ti_match_first()` are compared
  (not those of `ti_match_first_term()`, `ti_match_all()` and
  `ti_candidates()`);
* `GKC_UCM_CHECK`: a unit that the unit tables find must also be found by the
  tree; `GKC_UCM_WALK_CHECK`: the walk that reads the term against the walk over
  the preorder array; `GKC_UCM_FAIL_TEST=N`: the unit trees stop after N
  units, as after a failed allocation;
* `GKC_DEMOD_CHECK`: the demodulator of the tree against the list;
  `GKC_DEMOD_NORM_CHECK`: the one-pass normal form against a full rebuild;
* `GKC_SCUT_CHECK`: the strong cut of the trees against the lists;
* `GKC_DC_CHECK`: the double cut of the index against a scan of all filed
  binaries.

The self test of the tree is the strategy key `ti_selftest`, run by
`Test/termindex/selftest.sh` on any input files (`-c` for the compressed form,
`-m 2` and `-m 3` for the unit atoms with matching and with unification). The
regression cases are the `ti_*`, `ucm_*`, `ucm2_*` and `unit_tree_*` cases,
`Test/demod/` (`backdemod_*`), `Test/doublecut/` (`dcut_*`), `Test/gj/`, and
the unit cut cases of `Test/regress_cases.tsv`.
