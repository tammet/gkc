JSON-LD-LOGIC Input Format
==========================

JSON-LD-LOGIC is GKC's JSON input format. It embeds classical first-order
formulas in JSON, with optional semantic-web compatibility via JSON-LD keys.

A file is read as JSON-LD-LOGIC only when the suffix of its name starts with
`.js` (`.jss` selects the streaming reader); any other file goes to the TPTP
and simple-syntax parser. The files are JSON with the addition of C-style
comments (`//` line comments and `/* ... */` block comments).

See also https://github.com/tammet/json-ld-logic for the format proposal.


File Structure
--------------

A GKC input file is a JSON array of statements. Each statement is either:

  * A bare formula (JSON array), treated as an axiom
  * An annotated formula (JSON object), using keys such as `@logic`,
    `@name`, `@role`, and `@question`

Example:

    [
      // bare fact
      ["bird","tweety"],

      // named rule
      {"@name": "birds_fly",
       "@logic": [["bird","?:X"], "=>", ["flies","?:X"]]},

      // question
      {"@question": ["flies","tweety"]}
    ]


Top-Level JSON Keys
--------------------

### Formula keys

  * **`@logic`** (array): The logical formula content. Required unless
    `@question` is used.

  * **`@question`** (array): Marks the formula as a question/goal to prove.
    Shorthand for `{"@logic": ..., "@role": "question"}`.

### Metadata keys

  * **`@name`** (string): Name identifier for the clause, used in
    proof output. A formula without a name gets the name `frm_N`, where N is
    its place in the file: `[in,frm_1] bird(tweety).`

  * **`@role`** (string): Role of the statement in the problem. Values:
    - `"axiom"`: background knowledge (default if no role specified)
    - `"assumption"`: assumed true for this problem
    - `"hypothesis"`: hypothesis to test
    - `"conjecture"`: goal to prove (negated internally)
    - `"negated_conjecture"`: already-negated goal
    - `"question"`: question to answer (like conjecture but may seek
      variable bindings)

    Another role value is an input error:
    `{"error": "error in formula nr 2: unknown role value used"}`. A key that
    starts with `@` and is not listed here is ignored. A `"conjecture"` of a
    JSON file gives `% SZS status Unsatisfiable` with `-tptp`; only a TPTP
    `fof` conjecture gives `Theorem`.

### Structural keys (JSON-LD compatibility)

  * **`@context`**: JSON-LD context for URI expansion
  * **`@graph`**: Contains a list of nested formula objects
  * **`@id`**: Identifier for JSON-LD objects
  * **`@type`**: Type annotation
  * **`@list`**: Marks a list structure
  * **`@set`**: Marks a set structure
  * **`@base`**: Base URI for relative references when used inside `@context`
  * **`@value`**, **`@vocab`**: read as in JSON-LD

A JSON-LD node object without `@logic` becomes triples: `{"@id":"john",
"father":"pete"}` gives `$arc(john,father,pete)`. Inside `{"@id":"g1",
"@graph":[...]}` the same object gives `$narc(john,father,pete,g1)`. `@base`
expands an id: `'http://x.org/john'`.

### Include key

  * **`@include`** (string): Path to a file to include. The file is parsed
    and its contents added to the problem. Searched in: the folder of the
    JSON file that contains it; if not found there, the folder of the `TPTP`
    environment variable, or `/opt/TPTP/` when `TPTP` is not set. A file whose
    name does not have a suffix starting with `.js` is read as TPTP or simple
    syntax.

GKC is a classical prover. GK-only confidence annotations, default-rule
blockers, and similarity metadata are outside this format reference and are
not interpreted here as GK's nonclassical mechanisms. The parser knows the GK
connective `"@"` and the GK role `"ask"`, but gkc does not use them: the role
`"ask"` is an input error (`unknown role value used`).


Formulas
--------

Formulas are encoded as JSON arrays. The encoding depends on the
logical structure:

### Atoms (atomic formulas)

An atom is a JSON array with a predicate name followed by arguments:

    ["bird","tweety"]              // bird(tweety)
    ["father","john","pete"]       // father(john, pete)
    ["p"]                          // p (propositional)

### Negated atoms

Prefix the predicate name with `-`:

    ["-bird","tweety"]             // not bird(tweety)
    ["-flies","?:X"]               // not flies(X)

### Rules (implications)

Use `=>` as an infix operator in a three-element array:

    [["bird","?:X"], "=>", ["flies","?:X"]]

This is equivalent to the clause `[["-bird","?:X"], ["flies","?:X"]]`.

Reverse implication:

    [["flies","?:X"], "<=", ["bird","?:X"]]

### Biconditionals

    [["p","?:X"], "<=>", ["q","?:X"]]

### Disjunctions (OR)

A clause (disjunction of literals) is a JSON array of arrays:

    [["-bird","?:X"], ["flies","?:X"]]

This means: `not bird(X) OR flies(X)`.

Explicit OR operator:

    [["p","a"], "|", ["q","b"]]

### Conjunctions (AND)

    [["p","?:X"], "&", ["q","?:X"]]

### Negation

Prefix operators `not`, `~`, or `-` negate a formula:

    ["not", ["flies","?:X"]]
    ["~", ["flies","?:X"]]
    ["-", ["flies","?:X"]]

### Quantifiers

Explicit quantifiers (usually unnecessary since free variables are
implicitly universally quantified in clauses):

    ["forall", ["?:X","?:Y"], [["father","?:X","?:Y"], "=>", ["parent","?:X","?:Y"]]]
    ["exists", ["?:X"], ["bird","?:X"]]

### Conditional (if-then)

    ["if", ["bird","?:X"], "then", ["flies","?:X"]]

With multiple conditions and consequences:

    ["if", ["bird","?:X"], ["small","?:X"], "then", ["canary","?:X"]]


Variables
---------

Variables are strings prefixed with `?:`:

    "?:X"       "?:Y"       "?:Name"       "?:Thing1"

Free variables in a clause are implicitly universally quantified.

The variable list of a quantifier may also give a plain capitalized name:
`["forall", ["X"], ["p","X"]]` binds `X`. `-convert -json` writes variables
in this form. Outside a quantifier, `"X"` is a constant.

Blank nodes (JSON-LD style) use `_:` prefix: `"_:node1"`. A blank node is a
plain constant: an answer shows it as `$ans('_:node1')`.


Special Predicates
------------------

### $ans - Answer collection

The `$ans` predicate marks which variable bindings to report:

    [["bird","?:X"], "=>", ["$ans","?:X"]]

This asks "what X is a bird?" and reports the bindings found.

The convenience `@question` form constructs the corresponding answer query:

    {"@question": ["bird","?:X"]}

### $arc and $narc - RDF triples

For semantic web / RDF data:

    ["$arc", subject, predicate, object]        // unnamed triple
    ["$narc", subject, predicate, object, id]   // a triple of the graph id (the @id of the enclosing @graph)

### List operations

  * `["$list", head, tail]`: cons operation
  * `$first`: first element of a list
  * `$rest`: rest of a list (tail)
  * `$nil`: empty list
  * `$is_list`: test if the argument is a list: true for a `$list` term and
    `$nil`, false for a number and a distinct symbol; for another constant or
    term it stays unevaluated, since equality could make it a list

A list is written `{"@list":[1,2,3]}` (or `{"@set":[...]}`), which gives
`$list(1,$list(2,$list(3,$nil)))`, or with `["$list",head,tail]`. A plain JSON
array `[1,2,3]` in the place of a term is an error: it is read as an atom.

### Arithmetic

Predicates:

  * `$less`, `$greater`, `$lesseq`, `$greatereq`: comparison
  * `$is_int`, `$is_real`, `$is_number`, `$is_atom`, `$is_map`: type tests

Functions:

  * `$sum`, `$product`, `$difference`, `$quotient`, `$uminus`: operations
  * `$quotient_e`, `$quotient_t`, `$quotient_f`, `$remainder_e`,
    `$remainder_t`, `$remainder_f`: integral quotients and remainders
  * `$floor`, `$ceiling`, `$round`, `$truncate`: rounding
  * `$to_int`, `$to_real`: conversions

Infix shorthand: `+`, `-`, `*`, `/` in terms.

The strings `"+"`, `"-"`, `"*"` and `"/"` are the arithmetic of gkc. A
comparison is written `$less` and the others above: an atom `["<",1,2]` is not
evaluated (the TPTP printer prints an atom named `<` as `$less`, but gkc does
not compute it). A
plain symbol with one of these names, such as the quoted name `'+'` of a TPTP
problem, is written with single quotes inside the string: `"'+'"`. The JSON
output of gkc writes such a symbol in this form, so a proof read back keeps its
meaning.

### String predicates

  * `$is_distinct`: test if the argument is a string (distinct symbol): true
    for a distinct symbol, false for a number and a list; for another constant
    or term it stays unevaluated
  * `$strlen` (a function): string length, `[["$strlen","#:abc"],"=",3]`
  * `$substr(A,B)`: test whether distinct symbol A is a substring of B
  * `$substrat(A,B,N)`: test whether A occurs in B at zero-based position N

### Equality

    ["a", "=", "b"]         // a equals b
    ["a", "!=", "b"]        // a does not equal b


Logical Operators Summary
--------------------------

| Operator    | Meaning               | Position   |
|-------------|-----------------------|------------|
| `=>`        | Implication           | Infix      |
| `<=>`       | Biconditional         | Infix      |
| `<=`        | Reverse implication   | Infix      |
| `<~>`       | Negated equivalence   | Infix      |
| `&`, `and`  | Conjunction           | Infix      |
| `\|`, `or`  | Disjunction           | Infix      |
| `~\|`       | Negated disjunction   | Infix      |
| `~&`        | Negated conjunction   | Infix      |
| `not`,`~`,`-`| Negation             | Prefix     |
| `=`         | Equality              | Infix      |
| `!=`,`-=`,`~=`| Inequality          | Infix      |
| `forall`    | Universal quantifier  | Prefix     |
| `exists`    | Existential quantifier| Prefix     |
| `if...then` | Conditional           | Keyword    |


Comments
--------

GKC's JSON parser supports C-style comments:

    // This is a line comment

    /* This is a
       block comment */

These are extensions to standard JSON, enabled by the YAJL parser.


Distinct Symbols (Strings)
----------------------------

JSON strings prefixed with `#:` are treated as distinct symbols (typed
constants unequal to syntactically different distinct symbols):

    ["kind", "#:person"]


Complete Example
-----------------

A file combining facts, a rule, and a question:

    [
      ["bird","tweety"],
      {"@name": "birds_fly",
       "@logic": [["bird","?:X"], "=>", ["flies","?:X"]]},
      {"@question": ["flies","tweety"]}
    ]

Running:

    ./gkc example.js -parallel 0

Expected result: `proof found`.
