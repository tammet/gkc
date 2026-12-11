# Indexes, Unit Cuts and Demodulation

This document describes how gkc finds the clauses that simplify a new clause:
the unit cuts, the strong cut, the double cut, unit subsumption, and forward
and backward demodulation, with the indexes behind them. The keys are in
`Doc/strategy_reference.md`; the matching operations themselves are in
`Doc/TERM_MATCHING.md`.

## 1. The indexes

| Index | File | Holds | Used by |
| --- | --- | --- | --- |
| Atom hash lists | `Reasoner/clstore.c`, `Reasoner/hash.c` | active clauses, by the hashes of the first symbols of their literals | resolution, paramodulation, subsumption |
| Unit tables | `Reasoner/subsume.c`, `Reasoner/hash.c` | unit clauses, by the hash of their atom | the cut and subsumption by an equal unit |
| Unit trees | `Reasoner/termindex.c`, used in `Reasoner/subsume.c` | one perfect discrimination tree of unit atoms per sign | the cut and subsumption by a more general unit |
| Demodulator tree | `Reasoner/termindex.c`, used in `Reasoner/rewrite.c` | the left sides of the oriented unit equations | forward demodulation |
| Strong cut index | `Reasoner/cutindex.c` | unit clauses, in trees of their atoms | the strong cut |
| Double cut table | `Reasoner/cutindex.c` | two-literal clauses, by predicate, sign and the top symbols of their first arguments | the double cut |
| Back demodulation index | `Reasoner/backdemod.c` | the terms of the literals of the active clauses | backward demodulation |

### The perfect discrimination tree

`Reasoner/termindex.c` stores terms as paths: the symbols of the term in
preorder. A constant is its own `gint`, compared as an integer; no hash is
computed. The variables of a stored term are numbered by their first occurrence,
so the variants of a term share one path. A query walks the tree and binds the
variables of the tree; it finds the stored terms that are equal to the query
term or more general, with the substitution. The tree can be compressed (a node
holds a run of symbols; key `tree_compress`). This follows the perfect
discrimination tree of E.

The trees are built only in 64-bit builds. A 32-bit build (the browser build)
and a build with `-DGKC_NO_TERM_INDEX` use the hash lists and the unit tables
alone, with the defaults of before December 2026 (see the build macros in
`Doc/DEVELOPMENT_GUIDE.md`).

## 2. Unit cuts and unit subsumption

* **Unit cut.** A literal of a new clause is removed when a stored unit of the
  other sign is equal to it or, with `unit_cut_match` (the default in a 64-bit
  build), more general: the unit `p(X,a)` cuts `-p(b,a)`. The unit tables are
  asked first and the unit trees find what they miss. The unit is a parent of
  the step.
* **Unit subsumption.** A new clause is dropped when a stored unit of the same
  sign is equal to one of its literals, or more general with
  `unit_subsume_match`.
* **Which units.** `unit_tree_units` 2 (the default) files a unit in the trees
  when its clause becomes active; 1 files every kept unit.
* **The picked clause.** With `pick_full_simplify` (the default in a 64-bit
  build) the picked clause is rewritten and cut by the unit tables and the
  trees, repeated until nothing changes (at most 8 rounds).

## 3. The strong cut

The strong cut removes a literal when a stored unit of the other sign matches
it, or unifies with it when the clause has at most one literal with variables.
It is on in the short runs of the automatic schedule (under 2 s). With
`strong_cut` 1 the cutting unit is found in the trees of the strong cut index;
otherwise in the hash lists. Both give the same cuts.

## 4. The double cut

A stored two-literal clause `~A | B` removes `A` from a clause `A | B | R`: the
resolvent `B | R` subsumes the clause. gkc does this for resolvents (the legacy
check) and, with `double_cut_exact` and `double_cut_pick_match`, for the picked
clause after its rewriting and unit cuts, exactly or by matching.

## 5. Demodulation

* **Forward demodulation.** An oriented unit equation `l = r` (with `l > r` in
  the term ordering) rewrites the instances of `l` in a new clause. The left
  sides are found in the demodulator tree. By default (`demod_derived` 1) every
  derived clause is rewritten right after its build; with 0 only the picked
  clause is rewritten. `demod_unoriented` also uses equations that the ordering
  does not orient, when the instance of the rewritten side is greater.
* **Backward demodulation** (`back_demod`). A picked unit equation rewrites the
  active clauses that contain an instance of its left side. Such a clause is
  removed from the active clauses, and its rewritten form is derived again and
  picked first. The terms of the active clauses are found in the index of
  `Reasoner/backdemod.c`. The unit equality schedule uses it through
  `back_demod_auto`.
* **Ground joinability** (`ground_join`, `Reasoner/gjoin.c`). A unit equation
  whose two sides join for every ground substitution is discarded.

## 6. Checks of the indexes

Each index has a check build that compares its answers with the plain lists on
every call (`GKC_UCM_CHECK`, `GKC_DC_CHECK`, `GKC_DEMOD_CHECK`,
`GKC_SCUT_CHECK` and others; see `Doc/DEVELOPMENT_GUIDE.md`). The self test of
the tree is the strategy key `ti_selftest` with the inputs of
`Test/termindex/`. Other tests are in `Test/demod/`, `Test/doublecut/`,
`Test/gj/` and the unit cut cases of `Test/regress_cases.tsv`.
