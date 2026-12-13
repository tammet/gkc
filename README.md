# GKC

GKC is an automated theorem prover for first-order logic with equality. It
reads a set of axioms and a question, and it searches for a proof that the
question follows from the axioms. When it finds one, it prints the proof
step by step. A question with variables gets answers: the values of the
variables for which the proof holds.

GKC is also built for large knowledge bases. It can load millions of
axioms into shared memory once and then answer many queries against them,
each in a separate fast process.

You can try GKC in a browser at [logictools.org](https://logictools.org/),
which runs the current version compiled to WebAssembly. The page
[logictools.org/json.html](https://logictools.org/json.html) takes logic in
JSON (JSON-LD-LOGIC).

## What GKC reads and writes

* **Input:** TPTP FOF and CNF, a simpler Prolog-like notation of the same
  logic, and JSON-LD-LOGIC (logic in JSON). Files of different languages can
  be given together.
* **Logic:** first-order logic with equality, integer and real arithmetic,
  lists, distinct symbols (strings), and answer variables (`$ans`).
* **Output:** the result and the proof, in a plain form, as TPTP with SZS
  status lines, or as JSON. GKC can also convert the input between the
  languages and print its clauses.
* **Not supported:** typed logic (TPTP TFF) and higher-order logic (THF).
  GKC does not build models: it reports a proof, or that it found none in the
  time given. It never claims that a problem has no proof.

## Running GKC

The Linux binary is built by `./compile.sh` at `gkc`. The binaries for macOS
and Windows in `bin/` are builds of version 2.0.0. The browser build in
`html/` is the older version 1.0.4: it does not have the options and keys of
version 2.0 (such as `-strategies`, `-addkeys`, `-arith`, `avatar` and
`term_ordering`). [`bin/README.md`](bin/README.md) gives the build commands of
each platform (`compile.sh`, `compile_osx.sh`, `compile.bat`,
`compile_wasm.sh`, and the `makefile`). A build of the current version takes
the same arguments on every platform.

```sh
./gkc Examples/steam.txt                      # prove; the automatic mode
./gkc problem.p -tptp -seconds 60             # TPTP output with SZS status, 60 s limit
./gkc axioms.txt query.txt                    # several files together
./gkc problem.p -parallel 1 -print 12         # one process; show each run
./gkc problem.p -strategytext '{"strategy":["negative_pref"],"max_seconds":10}'
./gkc problem.p -clausify -tptp               # print the clauses, no search
./gkc -readkb big_kb.txt                      # load a knowledge base into shared memory
./gkc -usekb query.txt                        # a query against the loaded knowledge base
```

* `-seconds N` limits the whole call to N seconds of wall time. Without it,
  GKC runs until its schedule ends.
* `-parallel N` sets the number of processes; the default is 4 on Linux and
  macOS. Windows and the browser build run one process.
* `-print N` sets the amount of output: 1 gives the result line only, 10
  (the default) the proof, 12 every run, 13 the whole schedule.
* A TPTP `include` is looked up next to the including file, then in the
  folder of the environment variable `TPTP`.
* `-help` lists all options. They are described in
  [`Doc/cli_reference.md`](Doc/cli_reference.md).

## How GKC searches

Without a strategy from the user, GKC analyses the input and writes its own
schedule: several hundred short searches (runs) with different settings, in
blocks of 0.1, 1, 5, 25 and 125 seconds per run. The 4 processes take the
runs in turn, and the first proof ends the call. The schedule depends on the
kind of the problem and on its size ([`Doc/AUTOMATIC_SCHEDULE.md`](Doc/AUTOMATIC_SCHEDULE.md)).

The main methods:

* **The given-clause search** with several queues (by role, weight and age):
  binary resolution with literal selection, hyperresolution, factoring, and
  paramodulation ordered by the term orderings KBO or LPO.
* **Simplification:** rewriting by equations (forward and backward
  demodulation), unit cuts and subsumption through discrimination trees, the
  strong and the double cut. These methods find more simplifications than
  GKC 1.0.4 did, and the default settings are faster
  ([`Doc/INDEXES_AND_CUTS.md`](Doc/INDEXES_AND_CUTS.md)).
* **Input processing:** clausification with short definitions, equality
  resolution and presaturation of the input, unfolding of definitions,
  flattening of the goal, and lower weights for the symbols of the goal
  ([`Doc/INPUT_PROCESSING.md`](Doc/INPUT_PROCESSING.md)).
* **Axiom selection** (SInE) on formulas and on clauses, for large axiom sets.
* **Ground methods:** the input clauses are grounded, given to the SAT solver
  PicoSAT, and checked with congruence closure and E-matching; Inst-Gen
  ([`Doc/GROUND_METHODS.md`](Doc/GROUND_METHODS.md)).
* **AVATAR:** splitting of clauses guided by a SAT solver
  ([`Doc/AVATAR_AND_SPLITTING.md`](Doc/AVATAR_AND_SPLITTING.md)).
* **Parallel runs** in separate processes (`fork`), and helper processes that
  read a large input again with other settings
  ([`Doc/PERFORMANCE_AND_PARALLELISM.md`](Doc/PERFORMANCE_AND_PARALLELISM.md)).
* **The shared-memory knowledge base:** the axioms are parsed and indexed
  once, and each query process uses them without copying
  ([`Doc/SHARED_MEMORY.md`](Doc/SHARED_MEMORY.md)).

Each of these methods can also be turned on or off and tuned by a strategy
key, given by `-strategy FILE`, `-strategytext '{...}'` or `-addkeys '{...}'`.
[`Doc/strategy_reference.md`](Doc/strategy_reference.md) lists the keys with
their values and defaults. A language model or another program that helps a
user choose keys for a problem, or judge whether GKC suits a task, should
read that file and [`Doc/README.md`](Doc/README.md) first.

## Documentation

| Document | Contents |
|---|---|
| [`Examples/README.md`](Examples/README.md) | Tutorial and runnable examples |
| [`Doc/README.md`](Doc/README.md) | Documentation index and where to start |
| [`Doc/cli_reference.md`](Doc/cli_reference.md) | Commands and options |
| [`Doc/strategy_reference.md`](Doc/strategy_reference.md) | Strategy keys |
| [`Doc/AUTOMATIC_SCHEDULE.md`](Doc/AUTOMATIC_SCHEDULE.md) | The automatic schedule |
| [`Doc/json_ld_logic.md`](Doc/json_ld_logic.md) | JSON-LD-LOGIC input |
| [`Doc/OUTPUT_FORMATS.md`](Doc/OUTPUT_FORMATS.md) | Result lines, proofs, TPTP/SZS output |
| [`Doc/ARCHITECTURE.md`](Doc/ARCHITECTURE.md) | Program structure and execution flow |
| [`Doc/DEVELOPMENT_GUIDE.md`](Doc/DEVELOPMENT_GUIDE.md) | Development and testing |

## Main directories

```text
bin/           prebuilt binaries and their build notes
Main/          command-line entry point
Reasoner/      proof search and inference
Reasoner/schedule/  the tables of the automatic schedule
Db/            database and shared-memory code
Parser/        parser definitions
Builtparser/   checked-in generated parsers
Printer/       logical and proof output
Picosat/       the SAT solver PicoSAT
cjson/, json/  JSON libraries
html/          the browser build and its page
Jstest/        JSON input examples
Examples/      examples and tutorial
Share/         data and a binary (version 0.8.0) of the shared-memory experiments
Test/          tests
Doc/           user and implementation documentation
```

GKC is licensed under the GNU Affero General Public License version 3. Tanel
Tammet is the author and maintainer.
The folder `Picosat/` holds the SAT solver PicoSAT (version 965) by Armin
Biere, Johannes Kepler University, under the MIT licence in `Picosat/LICENSE`.
