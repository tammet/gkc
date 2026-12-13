# Output Formats and Proof Forms

This document describes what gkc prints: the result lines, the proofs in the
three output forms, the status lines of the TPTP form, and the outputs of the
conversion commands. `Doc/cli_reference.md` lists the options. The step names
of a proof are also explained with examples in `Examples/README.md`.

## 1. The three forms

| Option | Form | Used for |
| --- | --- | --- |
| none | plain text | people; the simple syntax of `Examples/` |
| `-tptp` | TPTP: SZS status line and a TPTP proof | other provers, proof checkers, CASC |
| `-json` | one JSON object | programs |

The form of the output does not depend on the form of the input: a TPTP problem
can get a plain proof, and a file in the simple syntax can get a TPTP proof.

At the default print level 10, gkc prints the result and, when it finds one,
the proof. It prints no statistics. Higher levels add information (see
`-print` in `Doc/cli_reference.md`):

* 11: the line `by run N fork M strategy {...}` with the run that found the
  proof, and the role of each step: `[in, axiom]` for an input clause and
  `[mp, 1, 2, fromaxiom]` for a derived one. The role words are `goal`,
  `assumption`, `axiom`, `extaxiom` (a formula of an included file),
  `fromgoal`, `fromassumption`, `fromga` (from a goal and an assumption),
  `fromaxiom` and `dp N` (`Reasoner/histprint.c`; `Examples/README.md`
  explains `fromaxiom`);
* 12: the start of every run with its strategy text;
* 13 and more: statistics of the input and of each run, and the planned runs
  of the automatic schedule.

## 2. Plain text

A proof found:

```
$ ./gkc Examples/example2.txt
result: proof found
for Examples/example2.txt 

answer: $ans(pete).
proof:
 1: [in] father(john,pete).
 2: [in] -father(john,X) | $ans(X).
 3: [mp, 1, 2] $ans(pete).
```

* `answer:` lines come only for a question with the `$ans` predicate; there
  is one line for each answer found.
* Each proof step is `N: [rule, parents...] clause`. A parent is the number of
  an earlier step. A parent `8.1` names literal 1 (counted from 0) of step 8.
  A merge step gives `N.i.j` (literals i and j of step N), and a
  paramodulation step gives the position of the term, such as `2.0.3`. In a
  `[=, ...]` step the numbers after the two parents are the unit equations
  that simplified the result. In JSON a parent with a literal prints as
  `[N,i]`.
* A propositional atom prints with the wrapper `$pr`: the input
  `p. -p|q. -q.` gives `1: [in] -$pr(p) | $pr(q).` (also with `-json` and
  `-clausify`). Only the TPTP form leaves the wrapper out. A clause with
  `$pr(q)` reads back as the same clause.
* `[in]` is an input clause; with a name in the input it is `[in,name]`.
* The last step is `false` or an answer clause.

The rules of the steps:

| Rule | Meaning |
| --- | --- |
| `in` | an input clause |
| `mp` | binary resolution |
| `simp` | resolution of a clause with unit clauses that removes literals |
| `=` | paramodulation: replacing equals by equals |
| `r=` | reflexivity: a literal `X != t` is removed when `X` and `t` unify |
| `merge` | factoring: two literals of one clause are unified into one |
| `fmp` | propagation: a literal of a rule is cut off with a unit |
| `inst` | a ground instance: `[inst, 3, c]` puts the constant `c` for the variable of step 3; more numbers are the steps that simplified the instance |
| `sat` | a propositional refutation: the listed ground steps are together contradictory |
| `urr` | unit resulting resolution with all the listed steps |
| `instgen` | a resolution step of the instance generation (Inst-Gen) |
| `arithinst` | an instance with numbers in place of variables, computed by the arithmetic |
| `split`, `splitdef`, `goaldef`, `ineqdef` | the splitting of clauses and the definitions of new symbols |
| `congruence` | a step of the congruence closure of ground equalities |
| `extprop` | a contradiction found by an external propositional step |

Without a proof, gkc prints `result: proof not found.` when all runs ended,
and the line `{"result": "time limit, proof not found"}` when the time limit
of `-seconds` stopped the search.

## 3. JSON

With `-json` the output is one JSON object:

```
$ ./gkc Examples/example2.txt -json
{"result": "proof found",

"answers": [
{
"answer": [["$ans","pete"]],
"proof":
[
[1, ["in"], [["father","john","pete"]]],
[2, ["in"], [["-father","john","?:X"], ["$ans","?:X"]]],
[3, ["mp", 1, 2], [["$ans","pete"]]]
]}
]}
```

A step is a list `[N, ["rule", parents...], clause]` with the rule names of
the plain form. A named input step is `["in", "a"]`. A clause is a list of
literals; a negative literal starts with `-`; a variable is a string `"?:X"`.
The last step of a proof without an answer has the clause `false`, which is
not a list. An `arithinst` step gives the values as a nested list:
`["arithinst", 1, [["V0",6],["V1",1]]]`. Without a proof the object is
`{"result": "proof not found"}` or `{"result": "time limit, proof not found"}`.
An error is `{"error": "..."}`.

## 4. TPTP

With `-tptp` gkc follows the SZS conventions of the TPTP world. The output has
exactly one status line, and for a proof a frame with the proof:

```
$ ./gkc -tptp Problems/SYN/SYN001+1.p
result: proof found
for Problems/SYN/SYN001+1.p 
% SZS status Theorem for Problems/SYN/SYN001+1.p 

% SZS output start CNFRefutation for Problems/SYN/SYN001+1.p 
fof('pel2', conjecture, (~~p <=> p),
  file('Problems/SYN/SYN001+1.p','pel2')). 
fof('pel2_$neg', negated_conjecture, ~((~~p <=> p)),
  inference(assume_negation,[status(cth)],['pel2'])).
fof('pel2_$sk', negated_conjecture, ((p & ~p) | (~p & p)),
  inference(negpush_and_skolemize,[status(esa)],['pel2_$neg'])).
cnf('1', plain, (p),
  inference(cnf_transformation,[status(thm)],['pel2_$sk'])).
cnf('2', plain, (~p),
  inference(cnf_transformation,[status(thm)],['pel2_$sk'])).
cnf('3', plain, ($false),
  inference(simplify,[status(thm)],['1','2'])).

% SZS output end CNFRefutation for Problems/SYN/SYN001+1.p 
```

### 4.1 The status line

| Status | When |
| --- | --- |
| `Theorem` | a proof of a FOF problem with a conjecture |
| `Unsatisfiable` | a proof of a problem without a conjecture, or of a CNF problem |
| `Timeout` | the time limit of `-seconds` stopped the search |
| `GaveUp` | all runs ended without a proof before the time limit |
| `InputError` | the input could not be read or parsed |

`Theorem` needs a TPTP `fof` conjecture: a conjecture of a JSON file and a
proof of a question in the simple syntax give `Unsatisfiable`. With answers,
the line `answer: ($ans(pete))` comes between the status line and `SZS output
start`. `-tptp` together with `-json` prints
`{"error": "do not set both -tptp and -json output parameters at the same time"}`
and exits with code 0. The LTB batch mode adds the lines
`% SZS status Started for ...` and `% SZS status Ended for ...` around each
problem.

gkc never prints `Satisfiable` or `CounterSatisfiable`: most runs of the
automatic schedule are incomplete, so the end of the runs proves nothing.

The outcomes of a call, with `-tptp` and without it (the plain form). The
column "checked" says whether a run of December 2026 confirmed the row.

| Outcome | line with `-tptp` | line without `-tptp` | exit code | checked |
| --- | --- | --- | --- | --- |
| proof found | `% SZS status Theorem` or `Unsatisfiable`, then the proof | `result: proof found`, then the proof | 0 | yes |
| all runs ended without a proof | `% SZS status GaveUp` | `result: proof not found.` | 0 | yes |
| time limit of `-seconds` | `% SZS status Timeout` | `{"result": "time limit, proof not found"}` | 1 | yes |
| missing input file | `{"error": "could not open file ..."}`, then `% SZS status InputError` | the `{"error": ...}` line | 1 | yes |
| missing file of an include line | the same as for a missing input file | the `{"error": ...}` line | 1 | yes |
| syntax error | `{"error": "syntax error, ..."}`, then `% SZS status InputError` (with `-convert -tptp` only the `{"error": ...}` line) | the `{"error": ...}` line | 1 | yes |
| unknown command line option | `Error: unknown keyword ...` (no SZS line), then the usage text of `-help` | the same | 1 | yes |
| memory limit | not checked | not checked | not checked | no |

With `-tptp` a proof also prints the lines `result: proof found` and
`for <file>` before the status line, as in the example above.

### 4.2 The proof

Between `SZS output start` and `SZS output end` there are only formulas and
clauses, each with its source:

* An input formula keeps its role and gets `file('<file>','<name>')`. A
  formula of the problem file keeps its name. A formula of an included file
  prints as `'$inc_<name>'`, and its source names that file. With several
  input files on the command line, the source of a named formula names the
  input file that holds it. An input clause without a name gets
  `file('<file>')` as its source, with the first input file.
* A name prints in single quotes, with a backslash before a quote in it:
  `'ax\'1'`. An integer name prints as the integer, in the step, in
  `file(...)` and as a parent: `fof(3, conjecture, ...)`; so does a signed
  integer name such as `-3`, and `'007'` keeps its quotes. The names made from
  an integer name have quotes: `'3_$neg'`, `'3_$sk'`. A path in `file(...)`
  has a backslash before a quote and before a backslash.
* A name from JSON input with a single backslash prints it doubled
  (`'a\\b'`). A control character in a name (a tab, a newline) has no TPTP
  form and prints as a space.
* A conjecture `c` is followed by its negation `c_$neg`
  (`assume_negation`, `status(cth)`) and by the result of the negation push
  and Skolemization `c_$sk` (`negpush_and_skolemize`, `status(esa)`). Every
  other formula `a` of the proof also gets a step `a_$sk` with the role
  `plain` (`negpush_and_skolemize`); when the formula has definitions, this
  step also cites them: `['big','big_$df2','big_$df1']`.
* A clause made by the clausification cites its formula
  (`cnf_transformation`). A definition made by the clausification
  (`cnf_naming`) prints as its own formula with the role `definition` and
  `introduced(definition,[new_symbols(definition,['$dfK'])])`, only when a
  step of the proof uses it. The printed formula is an equivalence,
  `('$df1' <=> (p1 & q1))`, even when the clausification made only the clauses
  of one direction (`-$df1 | p1`).
* A derived clause is `inference(rule,[status(thm)],[parents])`. The rules are
  `resolution`, `factorization`, `paramodulation`, `reflexivity`, `simplify`,
  `propagate`, `unit_resulting_resolution`, `instgen`, `arithinst`,
  `instantiation` (a ground instance; `ground_with(c)` gives the constants) and
  `cdclpropres` (a propositional refutation). `then_simplify`
  in the status list means that unit clauses simplified the result. Other
  steps: `split` and the AVATAR steps (`avatar_split`, `avatar_component`,
  `split_clause`, `split_definition`, `weakening`). The definitions of
  `flatten_goal`, `ineq_split` and `ground_split` print as
  `introduced(definition,...)`. A congruence step prints as
  `introduced(tautology,[congruence])` and an equality axiom as
  `introduced(tautology,[equality_axiom])`.
* gkc's own symbols (`$sk7`, `$df3`, `$ans`) are quoted (`'$sk7'`), since they
  are not defined TPTP words. A propositional atom prints without gkc's
  internal wrapper.

A proof of a helper process of the special block (see
`Doc/AUTOMATIC_SCHEDULE.md`) has the same form. The status line comes once,
also with `-parallel 4` or more.

Ground steps look like this (`ground_sat` on four clauses that need instances
with the constant `c`):

```
cnf('3', negated_conjecture, (~r(c)),
  file('p2_inst.p','c')).
cnf('4', plain, (~r(c)),
  inference(instantiation,[status(thm),ground_with(c)],['3'])).
cnf('5', plain, (~p(c)),
  inference(instantiation,[status(thm),ground_with(c)],['2','4'])).
```

In December 2026 E and Vampire checked the TPTP proofs of gkc:

* 268 proofs of CASC-J13 problems (FEQ, FNE and UEQ, one process, 3 s) and 4
  proofs with quoted, integer and path names: E and Vampire parsed all of
  them.
* With the conjecture given as an axiom, E and Vampire found each of a sample
  of 30 of these proofs contradictory.
* The 93 TPTP proofs of a test of the ground methods (with and without
  ground steps) and 5 CASC proofs with `-parallel 4`: both parsed each one and
  found it contradictory.

## 5. Derived clauses and conversions

* `-derived` prints every derived clause, whatever the print level.
* `-convert` with `-tptp` or `-json` prints the input formulas in that form.
  Formulas of the simple or TPTP syntax give `fof(...)` lines, and clauses
  give `cnf(...)` lines (`cnf('frm_1',axiom,father(john,pete)).`); with
  `-json` a named formula gives an object with `@name`, `@role` and `@logic`,
  and an unnamed clause a bare array. Without `-tptp` or `-json`, `-convert`
  prints nothing.
* JSON input converts only to TPTP: `-convert -tptp` prints `fof` lines;
  `-convert -json` and plain `-convert` print nothing. Both exit with code 1.
* `-clausify` prints the clauses of the clausification: in the simple syntax
  by default, with `-tptp` as `cnf(...)` lines, with `-json` as a JSON list
  (objects with `@name` and `@logic`, without `@role`; bare arrays for clauses
  without a name). Each clause gets the name of its formula, so a name can
  repeat; a clause without a name gets `cl_N`. The `%` lines of the
  clausification steps (`cnf_eq_res_del`, `cnf_pure` and others) come only
  above print level 15, and never with `-json`.

```
$ ./gkc Examples/steam.txt -clausify -tptp
cnf(pel47_1_1,axiom,(animal(X0) | ~wolf(X0))).
cnf(pel47_1_2,axiom,(wolf('$sk7'))).
...
```
