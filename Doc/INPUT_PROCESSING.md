# Input Processing: from the Input to the Clauses of a Run

This document lists, in order, the steps that change the input before and at
the start of the search. For each step it gives the code, the conditions and
limits, and how the step shows in a proof. The details of each key are in
`Doc/strategy_reference.md`; the clausification is described in depth in
`Doc/ARCHITECTURE.md` ("Clausification Internals").

Several of these keys are read before the input is parsed: from the top level
of `-strategytext`, of a strategy file, or of `-addkeys`. They are kept in
global variables (`wr_cnf_naming`, `wr_cnf_pure`, `wr_presat`, ...), not in
`glb`. In the runs of a schedule they have no effect. `eq_unfold` and
`flatten_goal` are the exceptions: they are also run keys (step 10), and the
automatic schedule puts them on its runs through the key `eqpre_auto` (step 10).
The automatic schedule changes the whole-input keys `pre_sine`, `cnf_naming`
and `presat` only in the helper processes of its special block (section 1a).
The KB commands `-readkb`, `-usekb` and `-readwritekb` set `cnf_naming` and
`cnf_eq_res_del` to 0.

## 1. The steps in order

| Step | Keys (default) | Code | Once or per run |
| --- | --- | --- | --- |
| 1. Parsing, with TPTP `include` | | `Parser/dbparse.c` | once |
| 2. Formula selection before the clausification | `pre_sine` (0) and its keys | `Reasoner/sine.c`, called from the parser | once |
| 3. Clausification with naming | `cnf_naming` (24), `cnf_neg_eqv` (0), `cnf_def_onedir` (0) | `Parser/dbclausify.c` | once |
| 4. Equality resolution with deletion | `cnf_eq_res_del` (1) | `Reasoner/cnfsimp.c` | once |
| 5. Pure predicates | `cnf_pure` (0) | `Reasoner/cnfsimp.c` | once |
| 6. Predicate elimination | `cnf_pred_elim` (0) | `Reasoner/cnfsimp.c` | once |
| 7. Presaturation | `presat` (2), `presat_min_clauses` (50) | `Reasoner/cnfsimp.c` | once |
| 8. Analysis of the clauses, the schedule | | `Reasoner/analyze.c`, `Reasoner/makeguide.c` | once |
| 9. Equality axioms for Inst-Gen | `cnf_eq_axioms` (0) | `Reasoner/cnfsimp.c` | once, used per run |
| 10. Goal and equality transformations | `eq_unfold`, `flatten_goal`, `ineq_split` (0) | `Reasoner/eqpreproc.c` | prepared once before the forks, chosen per run |
| 11. Axiom selection and the SInE order | `sine` (0), `sine_v2` (0) and its keys | `Reasoner/analyze.c`, `Reasoner/sine.c`, `Reasoner/rmain.c` | per run |
| 12. Weights of the goal symbols | `conj_sym_weight` (20) | `Reasoner/conjweight.c` | per run |

Steps 4 to 9 run in `wg_run_reasoner()` (`Reasoner/rmain.c`) on the clause
list of the local database, in this order. Steps 4 to 7 and 9 run only
without a shared knowledge base; step 8 runs always. A changed or new clause
is a new record with a history, so a proof shows the step. Steps 11 and 12 run
at the start of each run, before the input clauses go into the queues of the
search.

## 1a. The special block

A default call with 4 or more processes (`special_block` 1, not in the browser
build) can start helper processes. A helper is a new gkc process that reads the
input again with other whole-input keys and runs one short run. Each stage
applies only to its own size class of the problem (`special_stages` in
`Reasoner/makeguide.c`):

| Stage | Whole-input keys | Input clauses | Equality |
| --- | --- | --- | --- |
| 1 | `pre_sine` 1, scope 2, tolerance 10, depth 1 | 10000 to 500000 | yes |
| 2 | `pre_sine` 1, scope 1, tolerance 10, depth 3, `pre_sine_g` 16 | 10000 to 500000 | yes |
| 3 | `cnf_naming` 4 | 100 to 999 | no |
| 4 | `pre_sine` 1 with its defaults | 100 to 999 | no |
| 5 | `presat` 0, with a ground check run | 1000 to 10000 | yes |

A helper gets the output options of the call (`-tptp`, `-json`), and
`pre_sine` acts with every output mode (step 2).

`pre_sine` is not a default because it loses proofs as a key of the whole
call: on the 143 CASC-J13 problems with 1000 or more clauses, `pre_sine` 1
gave 26 proofs against 84 without it (+5/−63). The helpers keep the gain of
the few problems that need it. `Doc/AUTOMATIC_SCHEDULE.md` describes the block
in the schedule.

## 2. The steps

### Step 1: parsing

The parser reads the simple syntax, TPTP (FOF and CNF) or JSON
(`Doc/json_ld_logic.md`). A file whose suffix starts with `.js` is read as
JSON; any other file as TPTP or the simple syntax (`Doc/cli_reference.md`,
Input Formats). `Examples/README.md` describes the simple syntax: the signs
`+ - * /` are not part of a name (`a-5` is `a - 5`), the usual operator
precedence holds (`p(1+2*3)`), signed numbers and infix `/` are read, and a
quoted `'+'` is a plain symbol. An arithmetic term in the place of a literal
is an input error, whose message says to write such a name in quotes. Ground
arithmetic is computed when the input is read: the input `p(1+2*3).` shows in
a proof as `1: [in] p(7).` The parser follows TPTP `include` lines, and
honours a selection list: `include('f',[x1])` reads only the formula `x1`; a formula of an
included file records the file as its source. The path of an include line
is first taken relative to the folder of the file that holds the line (so a
nested include is relative to the included file); if the file is not there,
gkc looks in the folder of the environment variable `TPTP`, or in
`/opt/TPTP` when `TPTP` is not set. A missing include file is an input
error: with `-tptp`, `% SZS status InputError` and exit code 1. The error
line names the last path that gkc tried. A formula keeps its role and
its source for the proof. A formula of the problem file keeps its name; a
formula of an included file gets the prefix `$inc_` on its name, and its
source `file(...)` keeps the old name. The formulas are in a memory pool
(`Db/dbmpool.c`) until they are clausified.

### Step 2: `pre_sine`

SInE selection on the formulas, before they are clausified
(`wr_sine_select_input()` in `Reasoner/sine.c`, called by the parser). The
seeds are the conjectures, negated conjectures, hypotheses and assumptions;
with `pre_sine_scope` 2 also every formula of the problem file itself. A
symbol triggers a formula when it is among the rarest symbols of the formula,
with the tolerance `pre_sine_tol` (in tenths; 15 is 1.5). With `pre_sine_g`
G, a symbol that occurs in at most G formulas triggers all of them. The
formulas reachable from the seeds through the triggers, at most
`pre_sine_depth` (3; 0 unbounded) steps deep, are kept and the others
dropped. The graph of the formulas and symbols (`struct sine_graph`) is made
for one selection and freed after it. The selection affects all runs of the
call. `pre_sine` acts with every output mode, on the input of the TPTP and
simple-syntax parser (a clause of the simple syntax has no role, so it is a
seed and is kept; JSON input is not selected). It does not act with
`-convert`, during `-readkb`, or on an included file by itself.

### Step 3: clausification

A conjecture is negated first: `fof(c,conjecture,F)` becomes `~F` with the
role `negated_conjecture`, and its free variables are existential. A clause
`cnf(c,conjecture,C)` is read as `fof(c,conjecture,C)` and negated in the same
way (a clause with n literals gives n unit clauses); a `cnf` formula with a
quantifier is still an input error. A `negated_conjecture` is read as it is.

Negation normal form, miniscoping, Skolemization and distribution
(`Parser/dbclausify.c`). With `cnf_naming` N, a subformula that would make
more than N clauses is replaced by a new predicate `$dfK` of its free
variables, with its definition. With `cnf_naming` above 0 a definition has
the direction of its place: `d => F` for a positive place, `F => d` for a
negative place, both under an equivalence. `cnf_def_onedir` acts only with
`cnf_naming` 0, on the older definitions: 1 gives only the clauses
`~def | part` (as Plaisted and Greenbaum); the default 0 gives both
directions.
`cnf_neg_eqv` 1 writes a negated equivalence as `(A | B) & (~A | ~B)`.

A large input is clausified formula by formula. While a formula is
clausified, the pool of the input has a limit of `CNF_HUGE_POOL_BYTES` (2e9
bytes, `Parser/dbparse.c`). When the pool would pass the limit, gkc undoes
the clausification of that formula. From then on, that formula and each later
formula get a pool of their own, so the input pool does not fill up.

**The proof.** In TPTP a conjecture `c` gets the steps `c_$neg`
(`assume_negation`) and `c_$sk` (`negpush_and_skolemize`); a definition prints
as a formula of its own, named `name_$dfK`; each clause is a
`cnf_transformation` step (`Doc/OUTPUT_FORMATS.md`).

### Step 4: `cnf_eq_res_del`

In an input clause, the first negative equation `X != t` with a variable side
`X` that does not occur in `t` is removed, and `t` is put for `X` in the
other literals; this repeats until no such literal is left
(`wr_cnf_eq_res_delete()`, `wr_cnf_eq_res_clause()`). A clause of one such
literal stays. Each step is a new clause with the role of the input clause.
The proof shows it as an equality reflexivity step:

```
 2: [in,a] p(X0) | -=(X0,f(b)).
 3: [r=, 2.1] p(f(b)).
```

In TPTP step 3 is `inference(reflexivity,[status(thm)],['2'])`.

### Step 5: `cnf_pure`

A predicate that occurs with one sign only in the input clauses makes every
clause with it removable; this repeats until no clause is removed
(`wr_cnf_pure_eliminate()`). An unused definition `$dfK` becomes pure and goes
too. Equality, answer literals and built-in predicates (a name starting with
`$`, other than a definition) are left alone. A propositional atom `$pr(p)`
counts as the predicate `p`. The step keeps satisfiability: a model of the
other clauses is extended by making the pure predicate true or false
everywhere. A removed clause is not in a proof.

### Step 6: `cnf_pred_elim`

Bounded predicate elimination, as in Davis and Putnam
(`wr_cnf_pred_eliminate()`). A predicate `P` is replaced by all its
resolvents when no clause has `P` twice, no resolvent is empty, and neither
the number of clauses nor the number of literals grows. Value 1 acts only on a
problem without equality; value 2 also with equality, and the resolvents are
then flattened. Nothing is done on a problem with arithmetic. Tautologies and
repeated literals are removed from a resolvent. Several predicates are
eliminated in one round when their clauses do not overlap; the rounds repeat
until none is eliminated, at most `PE_MAXROUNDS` (50) rounds. A predicate is
not eliminated when one of its clauses has a variable number of `PE_VOFF`
(1000) or more, when a resolvent would have more than `PE_MAXRESLEN` (30)
literals, when it has more than `PE_MAXPAIRS` (4000) pairs of clauses, or when
it occurs in a question (a clause with an answer literal). A resolvent has the history of a resolution step
from its two parents, so its role follows the parents.

### Step 7: `presat`

Input presaturation (`wr_presat_clauses()` in `Reasoner/cnfsimp.c`).

* `presat` 1: at most `PS_MAXPASSES` (8) passes. A tautology and a repeated
  literal are removed. A clause with a literal that is an instance of an
  input unit of the same sign is removed (unit subsumption); of two units, one
  that is an instance of the other is removed. A literal whose complement is
  an instance of an input unit is removed (unit cut); a clause that becomes a
  unit is a unit of the next pass.
* `presat` 2 (the default): first, only with equality and without
  arithmetic, at most `PS_MAXROUNDS` (4) rounds of rewriting by the input unit equations
  `l = r` with `size(l) > size(r)` and no variable more often in `r` than in
  `l` (at most `PS_MAXDEMODS`, 500, of them). Then the passes of 1, in every
  case.

Matching is one way, and an equality matches in both orders of its
arguments. A clause of a goal or an assumption is never removed, only
shortened, and the last literal of a clause is never cut: the empty clause is
left to the search. A changed clause is a simplification step from the old
one, with the units and the demodulators as the other parents. Its role is
the strongest of the roles of the old clause and of the goal and assumption
units and equations that changed it, so a clause cut by a goal unit becomes a
goal and is never removed afterwards. After a rewrite, `u = u` removes the
clause, a literal `u != u` is removed, and `cnf_eq_res_del` runs on the
clause. A clause with an answer literal is never changed. At most 60 units
cut one clause (`PS_MAXCUTS`), a rewritten clause of more than 2000 nodes is
not kept (`PS_MAXSIZE`), and the rewriting stops after 50000 rewrite steps.
`presat` is off with a shared knowledge base. Nothing is
done for fewer than `presat_min_clauses` (50) or more than 20000 clauses, for
more than `PS_MAXCLAUSES_NOEQ` (5000) clauses without equality, or when every
clause is a unit equation or disequation. The match checks have three limits,
each for its own step: `PS_MAXUNITCHECKS` (500000), `PS_MAXCHECKS` (2
million) and `PS_MAXDEMODCHECKS` (5 million).

### Step 8: analysis and the schedule

`wr_analyze_clause_list()` (`Reasoner/analyze.c`) counts the clauses by kind
and role, their lengths, depths and sizes, and the use of equality and
arithmetic, into the `sin_*` fields of `analyze_g`. `make_auto_guide()`
(`Reasoner/analyze.c`) turns them into the facts of the automatic schedule
(`guide_facts`), and `make_auto_runs()` (`Reasoner/makeguide.c`) writes the
runs from the tables (`Doc/AUTOMATIC_SCHEDULE.md`).

### Step 9: `cnf_eq_axioms`

The runs with `instgen` treat equality as an ordinary predicate. With
`cnf_eq_axioms` 1, the runs with `instgen` and the runs with `urr_equality` 1
get the equality axioms: reflexivity, symmetry,
transitivity and the congruence axioms of the function and predicate symbols
(`wr_cnf_make_eq_axioms()`). The names of the axioms are encoded once before
the forks (`wr_cnf_eq_axioms_prepare()`), since an encoding of a string
allocates in the database.

### Step 10: `eq_unfold`, `flatten_goal`, `ineq_split`

Before the forks, `wr_eqp_prepare()` (`Reasoner/eqpreproc.c`) reads the runs
of the strategy and makes one clause list for each distinct triple
(`eq_unfold`, `flatten_goal`, `ineq_split`) that a run uses, at most
`EQP_MAXVAR` (9); a run with a later triple takes the clause list of the
database. A list is a copy of the clause list, unfolded, then split, then
flattened. A run with a triple starts from its list
(`wr_eqp_run_list()`); the other runs take the clause list of the database,
which stays as it was. The analysis and the schedule see the clause list of
the database.

* `eq_unfold` (`wr_cnf_eq_unfold()`): a unit equation that defines a
  function is unfolded into all other clauses. The definition is then removed.
* `flatten_goal` (`wr_cnf_flatten_goal()`): each ground compound term of a
  goal clause gets a new constant `$gfK` and the equation `t = $gfK`. The
  equations print as `goaldef` steps. With 1 the goal clauses stay. With 2 the
  folded goal clauses replace them.
* `ineq_split` K (`wr_cnf_ineq_split()`): acts when the only goal clause is a
  unit `s != t` with a ground side of at least K symbols. The goal is replaced
  by `p(t)` and `-p(s)`, with a new predicate `ineq_splitN`. The two
  definition clauses of `p` print as `ineqdef` steps.

**`eqpre_auto`** (default 1) puts these keys on the runs of the automatic
schedule, only for a problem with equality, without arithmetic, without a
shared knowledge base and not in the LTB mode (`make_auto_guide()` in
`Reasoner/analyze.c`):

* Unit equality: `eq_unfold` 2 on the runs of `Reasoner/schedule/order.tsv`
  marked `eqpre`. When a goal clause has a ground compound subterm, also
  `flatten_goal` 2, by the number of input clauses: up to 5 clauses on extra
  runs; 6 to 15 on every run, with rescue runs without it; 16 and more on
  extra runs.
* Other problems with equality, fewer than 50 input clauses and a goal clause
  with a ground compound subterm: `flatten_goal` 1 on the runs marked `fg1`.
* Nothing for other problems.

On CASC-J13 UEQ at 60 s `eqpre_auto` raised the proofs from 104 to 146
(+48/−6); on the UEQ problems of CASC-J12 and CASC-30 at 10 s it gave +36/−5
and +32/−5.

The key `sine` computes its values on the clause list of the database. A
clause of the list of a run takes the value of its source clause
(`wr_eqp_sine_inherit()`). The key `sine_v2` selects on the list of the run.

### Step 11: axiom selection and the SInE order

At the start of a run (`Reasoner/rmain.c`):

* `sine_v2` (1 or 2): selection at the level of the input formulas
  (`wr_sine_select_clauses()` in `Reasoner/sine.c`). With 1 the clauses of
  the formulas not selected are not loaded; with 2 all clauses are loaded, and
  the selected ones come first in the order of the initial clauses
  (`wr_sine_order_initial()`).
* `sine`: the older selection on clauses by the SInE trigger relation
  (`wr_analyze_sine()` in `Reasoner/analyze.c`). It may turn itself off for the
  run.
* Without `sine` and `sine_v2`, a problem of more than 100 and fewer than
  10000 clauses, with fewer goal clauses than half of them, gets the SInE
  order: the initial clauses are ordered by their SInE depth
  (`sine_order_strat`).

The automatic schedule adds a block of runs with `sine_v2` when `sine_auto` is
1 (the default) for a problem that is not unit equality and has at least 50
input clauses. Some other runs of the schedule (rows of `urr_auto` and of the
ordinary first-order block) have `sine_v2` also without `sine_auto`. A shared
knowledge base turns SInE off. On CASC-J13 FOF problems with 50 or more
clauses, at 60 s, the `sine_auto` block raised the proofs from 192 to 215
(+23/−0); on CASC-30 it gave +15/−0.

### Step 12: `conj_sym_weight`

With `conj_sym_weight` W (more than 10, at most 100; 20 the default, 0 off),
a predicate, function or constant symbol of a goal or assumption clause weighs
`100/W` in place of 10 (5 with the default); the answer predicate and equality
are left out (`Reasoner/conjweight.c`). Clauses about the goal are then picked
earlier. Clause weights only go down, so the weight limits keep their meaning.
At 10 s on CASC-J13, `conj_sym_weight` 20 alone raised FEQ from 115 to 125
and UEQ from 47 to 55 proofs. With `cnf_naming` 24 and `cnf_eq_res_del` 1 the
three defaults together raised CASC-J13 at 60 s on one core: FEQ 150 to 168,
UEQ 80 to 103, FNE 68 to 68.
The table of the goal symbols is made once per process from the input clauses
(`wr_conj_sym_ready()`). The weights of a run are a byte table by the id of the
symbol, made again when W differs from the last run
(`wr_conj_sym_prepare_weights()`). A clause list of step 10 has its own table
of goal symbols, which includes its new symbols `$gfK`.

## 3. Printing the clauses

`-clausify` prints the clauses after step 7: after `cnf_eq_res_del`,
`cnf_pure`, `cnf_pred_elim` and `presat`, and then a top-level `eq_unfold` or
`flatten_goal` of the strategy. It does not apply `ineq_split`. The `%` lines of the steps come above print level 15. `-convert`
prints the formulas after step 1. See `Doc/OUTPUT_FORMATS.md`.

## 4. Tests

`Test/cnf/` (clausification, steps 3 to 6), `Test/predelim/` (step 6), `Test/presat/`, `Test/eqpre/`
and `Test/ineqsplit/` (step 10), `Test/sine/` (steps 2 and 11), and the cases
of `Test/regress_cases.tsv`.
