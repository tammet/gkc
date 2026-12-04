# Unit formulas of the clausification

Small first-order problems for the clausification (Parser/dbclausify.c). Each
case has an unsatisfiable variant (`_unsat`, a theorem) and a satisfiable
variant (`_sat`, the conjecture does not follow), built on the same axioms:

* f1: nested equivalences;
* f2: exclusive or;
* f3: a disjunction of four conjunctions (deep alternation);
* f4: a subformula that occurs twice, up to the name of the variable;
* f5: a subformula of one polarity only;
* f6: a quantifier inside a subformula that can be renamed;
* f7: an existential quantifier under an equivalence.
* f8: equality resolution with deletion (the switch `cnf_eq_res_del`): one and two
  literals `X != t` removed, `X != f(X)` and the ground `a != b` kept;
* f9: a clause `X != c` of one literal, which stays for the search.
* f12: `cnf_eq_res_del` on a goal clause: `~p(X) | X != a` becomes `~p(a)`,
  which the analysis counts as a goal clause (in_goal_count 1).
* f13: `cnf_eq_res_del` and SInE: the new clause `r(b)` gets a clause id above
  the ids of the input clauses (SInE stores its values by clause id). The
  regress case checks the proof of a run with `"sine":1`.
* f10: a disjunction of 1,500 conjunctions; with `cnf_naming` 8 about 1,500
  definitions, so the clauses form an & chain of that depth (`cnf_clean`);
* f11: `|` and `&` nested 400 levels deep (`cnf_name`). The files f10 and f11 are
  generated (their comments give the shape); before the repair of commit
  "cnf_naming: no large arrays in the frames of the recursion" gkc crashed on both
  with `cnf_naming` and an 8 MB stack. Their counts are those of that parent run
  with an unlimited stack.

The switches `cnf_neg_eqv` and `cnf_def_onedir` change the clausification without
new definitions: f1 and f2 test the negated equivalence in conjunctive form, f1 and
f3 the old definitions in one direction (`~def | part`).

The comment of each file gives the number of clauses that a plain CNF without
definitions gives, worked out by hand. E 3.5.11 and Vampire 5.1.0 agree on the
status of each file, and on the status of the clause set that
`gkc -tptp -clausify` prints for it. `-clausify` ends with the line
`% clausified: clauses N literals M definitions D`.
* f14_huge_formula_unsat.p (written by gen_f14_huge_formula.py): one axiom of
  more than 120000 list cells, with an existential and equivalences in a
  disjunction: 25034 clauses, 27 definitions, and a proof with a definition
  step.
