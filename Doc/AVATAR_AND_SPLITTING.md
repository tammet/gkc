# AVATAR and Clause Splitting

gkc has two ways to split a clause whose literals fall into parts that share no
variable: AVATAR (key `avatar`), which uses a SAT solver to choose the parts,
and splitting by new predicates (key `clause_split`), which uses no solver. Both
are off by default. The keys and their values are in
`Doc/strategy_reference.md` under `avatar` and `clause_split`.

## 1. AVATAR

The method follows AVATAR of Vampire (Voronkov, 2014).

* **Components.** A picked clause is split into components: groups of
  literals that share no variable with the other groups. A component `C` gets
  a propositional name `gkc_avatar_K`, defined as `gkc_avatar_K <=> ! [X] : C`.
  A component equal to an earlier one up to the names of its variables gets
  the earlier name.
* **The SAT side.** The split clause becomes the propositional clause
  `n1 | ... | nk` of the names of its components. PicoSAT (incremental) holds
  these clauses. Its model chooses one name of each split clause.
* **The first-order side.** For each name that is true in the model, its
  component is in the search as a clause with that name as its assumption.
  Each derived clause has a support: the set of names it depends on (the
  union of the supports of its parents).
* **Conflicts.** An empty clause with a non-empty support is a conflict: the
  negation of its support becomes a SAT clause, and the solver gives a new
  model. Clauses whose support is no longer true in the model are retired.
  Clauses without a support stay across model changes.
* **The end.** An empty clause with an empty support, or an unsatisfiable SAT
  side, is a proof.
* **Simplification.** A clause may simplify another clause only when its
  support is a subset of the other's. The keys `avatar_cond_reduce`,
  `avatar_kept_reduce`, `avatar_simp` and `avatar_min_model` change these rules
  and the model.

An AVATAR run uses resolution, factoring, paramodulation, subsumption,
demodulation and the basic unit cuts. Some other simplifications are off in it
(the reference lists them; `avatar_simp` turns some on again).

### The code

| File | Contents |
| --- | --- |
| `Reasoner/avatar.c` | the components and their names, the supports, the SAT calls, the model updates, the retiring of clauses, the statistics |
| `Reasoner/avatarproof.c` | the propositional part of the proof: the solver's refutation is replayed as reverse unit propagation (RUP) steps, with a work limit |
| `Reasoner/satsolver.c` | the calls of PicoSAT |

### The proof

An AVATAR proof needs `-tptp`. It has the definitions of the components, the
first-order steps with the names as literals, and the propositional steps:

```
fof('1',definition,(gkc_avatar_1 <=> (! [X1] : (t(X1)))),introduced(definition,[new_symbols(naming,['gkc_avatar_1'])])).
cnf('2',plain,(~gkc_avatar_1 | t(X)),inference(avatar_component,[status(thm)],['1'])).
cnf('3', axiom, (~t(b)),
  file('Test/avatar/conditional.p','e')).
cnf('4', plain, (~gkc_avatar_1),
  inference(resolution,[status(thm)],['2','3'])).
...
cnf('11',plain,(gkc_avatar_1 | gkc_avatar_2),inference(avatar_split,[status(thm)],['9','1','10'])).
cnf('12',plain,(gkc_avatar_2),inference(resolution,[status(thm)],['4','11'])).
...
cnf('16',plain,($false),inference(resolution,[status(thm)],['12','15'])).
```

* `avatar_component`: the clause `~name | C` of a component from its
  definition.
* `avatar_split`: the clause of the names from the split clause and the
  definitions of its components.
* The propositional refutation prints as resolution steps between clauses of
  names.

### In the automatic schedule

The tables of the automatic schedule (`Reasoner/schedule/runs.tsv`) have 14
runs with `avatar` 1, with different values of the other AVATAR keys.

## 2. Splitting by new predicates (`clause_split`)

A clause with two or more parts that share no variable, at least two of them
not ground, is replaced by:

* the clause `~n1 | ... | ~nk | G` of the names of the parts and the ground
  literals `G`;
* for a part `L` named for the first time, the definition clause `n | L`.

A name is a propositional symbol `gkc_split_K`, defined as
`n <=> ~(! [X] : L)`. A part equal to an earlier part up to the names of its
variables gets the earlier name. The value of the key chooses the clauses that
are split: 1 the input clauses, 2 also the kept derived clauses, 3 the input
clauses and each picked clause. The proof prints the definitions and the steps
`split_definition` and `split_clause`. The schedule has no run with this key.

## 3. Tests

`Test/avatar/` (AVATAR; `check_proof.py` checks the form of a proof) and
`Test/csplit/` (`clause_split`). The cases are rows of
`Test/regress_cases.tsv`.
