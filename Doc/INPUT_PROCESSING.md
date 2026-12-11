# Input Processing: from the Input to the Clauses of a Run

This document lists, in order, the steps that change the input before and at
the start of the search. The details of each key are in
`Doc/strategy_reference.md`; the clausification is described in depth in
`Doc/ARCHITECTURE.md` ("Clausification Internals").

Several of these keys are read before the input is parsed: from the top level
of `-strategytext`, of a strategy file, or of `-addkeys`. In the runs of a
schedule they have no effect. The automatic schedule uses them through the
helper processes of its special block (`Doc/AUTOMATIC_SCHEDULE.md`).

## 1. The steps in order

| Step | Keys (default) | Code | Once or per run |
| --- | --- | --- | --- |
| 1. Parsing, with TPTP `include` | | `Parser/dbparse.c` | once |
| 2. Formula selection before the clausification | `pre_sine` (0) and its keys | `Reasoner/sine.c`, called from the parser | once |
| 3. Clausification with naming | `cnf_naming` (24), `cnf_neg_eqv` (0), `cnf_def_onedir` (0) | `Parser/dbclausify.c` | once |
| 4. Equality resolution with deletion | `cnf_eq_res_del` (1) | `Reasoner/cnfsimp.c` | once |
| 5. Pure predicates | `cnf_pure` (0) | `Reasoner/cnfsimp.c` | once |
| 6. Predicate elimination | `cnf_pred_elim` (0) | `Reasoner/cnfsimp.c` | once |
| 7. Presaturation | `presat` (2), `presat_min_clauses` (50) | `Reasoner/analyze.c` | once |
| 8. Analysis of the clauses, the schedule | | `Reasoner/analyze.c`, `Reasoner/makeguide.c` | once |
| 9. Equality axioms for Inst-Gen | `cnf_eq_axioms` (0) | `Reasoner/analyze.c` | once, used per run |
| 10. Goal and equality transformations | `eq_unfold`, `flatten_goal`, `ineq_split` (0) | `Reasoner/eqpreproc.c` | prepared once before the forks, chosen per run |
| 11. Axiom selection | `sine` (0), `sine_v2` (0) and its keys | `Reasoner/analyze.c`, `Reasoner/sine.c` | per run |
| 12. Weights of the goal symbols | `conj_sym_weight` (20) | `Reasoner/conjweight.c` | per run |

## 2. The steps

1. **Parsing.** The parser reads the simple syntax, TPTP (FOF and CNF) or JSON.
   It follows TPTP `include` lines.
   A formula keeps its name, its role and its source for the proof.
2. **`pre_sine`.** SInE selection on the formulas, before they are clausified:
   the formulas reachable from the goals and hypotheses through their symbols
   are kept, the others dropped. It affects all runs of the call.
3. **Clausification.** Negation normal form, miniscoping, Skolemization and
   distribution. With `cnf_naming` N, a subformula that would make more than N
   clauses is replaced by a new predicate `$dfK` with its definition. In a TPTP
   proof such a definition prints as its own formula.
4. **`cnf_eq_res_del`.** In an input clause a literal `X != t` (with `X` not in
   `t`) is removed and `t` is put for `X` in the other literals.
5. **`cnf_pure`.** A predicate that occurs with one sign only makes its clauses
   removable.
6. **`cnf_pred_elim`.** Bounded predicate elimination: a predicate is replaced
   by all its resolvents when the clauses do not grow.
7. **`presat`.** A few cheap passes over the clauses: tautologies and repeated
   literals are removed, and literals that input units decide. With 2 (the
   default) first, for equality without arithmetic, a few rounds of rewriting
   by the input unit equations that make a term smaller. Only for inputs of at
   least `presat_min_clauses` clauses.
8. **Analysis.** The counts and facts of the clauses (`Reasoner/analyze.c`)
   choose the lists of the automatic schedule.
9. **`cnf_eq_axioms`.** The equality axioms for the runs with `instgen`.
10. **`eq_unfold`, `flatten_goal`, `ineq_split`.** Before the forks, gkc makes
    one clause list for each combination of these keys used by the runs. A
    run with them starts from that list. `eq_unfold` unfolds unit equations
    that define a function; `flatten_goal` replaces the ground compound terms
    of a goal by new constants with their defining equations; `ineq_split`
    replaces a goal `s != t` with a large ground side by two units `p(t)` and
    `-p(s)` with a new predicate.
11. **`sine`, `sine_v2`.** Axiom selection for a run: `sine` filters the
    clauses by the SInE trigger relation; `sine_v2` selects at the level of
    the input formulas, hard (`1`) or as an order of the initial ages (`2`).
12. **`conj_sym_weight`.** A symbol of a goal or assumption clause weighs less
    (`100/W`, so 5 with the default 20), so that clauses about the goal are
    picked earlier.

## 3. Printing the clauses

`-clausify` prints the clauses after step 7, and after step 10 when its keys
are given (the `%` lines of the steps come above print level 15). `-convert` prints the formulas after step 1. See
`Doc/OUTPUT_FORMATS.md`.

## 4. Tests

`Test/cnf/` (clausification, steps 3 to 6), `Test/presat/`, `Test/eqpre/`
and `Test/ineqsplit/` (step 10), `Test/sine/` (steps 2 and 11), and the cases
of `Test/regress_cases.tsv`.
