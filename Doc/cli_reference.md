# GKC Command-Line Reference

This file documents the command-line interface implemented by `Main/gkc.c`.
For input syntax, see `README.md`, `Examples/README.md`, and
`Doc/json_ld_logic.md`. For strategy JSON, see `Doc/strategy_reference.md`.

## Usage

```sh
gkc [options] <logic-file> [<logic-file> ...]
gkc -prove [options] <logic-file> [<logic-file> ...]
gkc -prove [options] -text '<logic text>'
gkc -prove [options] -jstext '<json logic text>'
gkc -readkb <logic-file> [<strategy-file>] [options]
gkc -usekb <query-file> [<query-file> ...] [options]
gkc -writekb <dump-file> [options]
gkc -loadkb <dump-file> [options]
gkc -readwritekb <logic-file> <dump-file> [<strategy-file>] [options]
gkc -deletekb [options]
gkc <tptp-ltb-batch-file> <output-directory>
gkc -help
gkc -version
```

If no primary command is given, `-prove` is assumed.

Options may generally appear before or after filenames. Non-option arguments
are treated as input or dump filenames according to the selected command.

## Input Formats

GKC accepts:

* simple/Otter-like text syntax;
* TPTP FOF/CNF-style input;
* JSON/JSON-LD-LOGIC input.

A filename whose final suffix begins with `.js` (including `.js`, `.json`, and
`.jss`) is imported through the JSON path. `.jss` selects the streaming JSON
reader. `-jstext` also forces JSON text input. Other text normally goes through
the simple/TPTP parser, with TPTP recognized during import.

Multiple input files are imported into the same database before proof search.
The current fixed arrays in `parse_cmdline()` allow at most nine files, nine
`-text` values, and nine `-jstext` values in one invocation.

Malformed JSON nesting beyond `PARSE_NESTING_DEPTH` (currently 4096), numeric
tokens outside the supported integer/real range, and invalid parser structures
produce input errors instead of being silently wrapped or written beyond parser
buffers. Parser source and checked-in `Builtparser/` copies implement the same
checks.

## Primary Commands

### `-prove`

Parse all input, build or read a strategy, and search for a proof or answers.
This is the default command.

```sh
./gkc Examples/example1.txt
./gkc -prove Examples/example1.txt -parallel 0
./gkc -prove -text 'p(a). -p(a).'
```

### `-readkb <logic-file> [<strategy-file>]`

Create a shared-memory KB from a logic file. GKC deletes any existing shared DB
with the same `-mbnr`, creates a new shared segment, imports the logic file, and
calls `init_shared_database()` to build shared reasoner indexes. Only the first
file argument is imported; `-text`, `-jstext`, `-strategy` and
`-strategytext` are ignored (the strategy comes only from the second file
argument). The same holds for `-readwritekb`.

On Unix, use at least `-mbsize 1000` when specifying a size explicitly. On
Windows, the explicit minimum is 100 MB. If omitted, the platform default is
used.

The optional second non-option argument is passed to shared index
initialization as a strategy filename.

```sh
./gkc -readkb Examples/steam_kb.txt -mbsize 1000
./gkc -readkb axioms.txt kb_build_strategy.json -mbnr 1001 -mbsize 2000
```

### `-usekb <query-file> [<query-file> ...]`

Attach an existing shared KB and create a writable local child database for the
query. A query file is optional: `-text` or `-jstext` alone are accepted, and
with no input at all the KB alone is searched. Query files, `-text`, and
`-jstext` values are imported into the local child DB; the shared KB is used as
background axioms.

`-clausify` is rejected with `-usekb`. `-convert` returns after parsing the
query input. SINE is disabled for shared-KB query runs in `rmain.c`.

```sh
./gkc -usekb Examples/steam_query.txt -mbnr 1000 -parallel 0
./gkc -usekb query.txt -text 'additional_query_fact(a).' -strategy query_strategy.json
```

See `Doc/SHARED_MEMORY.md` for the two-segment representation model and
read-only KB rules.

### `-writekb <dump-file>`

Attach the existing shared DB selected by `-mbnr` and write it to a dump file.
The dump holds the used part of the segment, about 960 MB for a KB built with
`-mbsize 1000`. The KB is attached read-only, so the dump takes no lock.

```sh
./gkc -writekb kb.dump -mbnr 1000
```

### `-loadkb <dump-file>`

Load a previously dumped database file into shared memory under the selected
`-mbnr`.

```sh
./gkc -loadkb kb.dump -mbnr 1000
```

### `-readwritekb <logic-file> <dump-file> [<strategy-file>]`

Build a shared KB from a logic file and immediately dump the resulting database
to disk. The shared DB remains present in memory after the dump.

```sh
./gkc -readwritekb axioms.txt kb.dump -mbsize 1000
```

### `-deletekb`

Delete the shared DB selected by `-mbnr`. This command is available on Unix-like
systems; on Windows the current code reports that it is unavailable.

```sh
./gkc -deletekb -mbnr 1000
```

### `-help`, `--help`

Print the built-in usage text from `Main/gkc.c`.

### `-version`, `--version`

Print the compiled GKC version.

### TPTP LTB batch mode

On Unix-like builds, if the first argument names a TPTP LTB batch file and the
second names an output directory, `gkc_ltb_main()` recognizes the batch marker
in the first ten lines and runs the listed problems in several time rounds.
This is a specialized competition path: it invokes `timeout` and child `gkc`
commands through the shell and is not available on Windows.

## Numeric Options

### `-seconds <n>`

Set a total search limit in seconds. `0` means no command-line limit. On Unix,
`gkc_main()` also installs an `alarm()` wall-clock deadline. The reasoner itself
uses `clock()`-based checks, and those are the only checks on Windows and
Emscripten. The value is stored in the local database header and copied into
each run.

```sh
./gkc Examples/example1.txt -seconds 30
```

Strategy files can also set per-run `max_seconds` / `max_dseconds` and total
`total_seconds` / `total_dseconds` limits.

### `-parallel <n>`

Set the number of worker processes for strategy runs. `0` and `1` both run
without forking and are useful for deterministic debugging. With `0` or `1`
the automatic mode uses its lists for one process: the same blocks with a few
rows moved for fast proofs of the examples (see `Doc/AUTOMATIC_SCHEDULE.md`). Values from 65
to 9999 are accepted by the command-line parser but capped at 64 in `rmain.c`.
Negative values and values from 10000 on are rejected. The default is 4. On Windows and Emscripten, GKC forces `parallel = 0`.

If omitted, `DEFAULT_PARALLEL == 4` is used on Unix-like builds. The parent only
waits for workers; it does not run a strategy.

Run number i (from 1) of a schedule goes to worker (i-1) mod N. Only one
process prints a result (the print token, `Doc/PERFORMANCE_AND_PARALLELISM.md`).
With 4 or more workers on Linux and an input file, the last worker also starts
the helper processes of the special block after the 1 s block
(`Doc/AUTOMATIC_SCHEDULE.md`).

```sh
./gkc Examples/example1.txt -parallel 0
./gkc Examples/example1.txt -parallel 4
```

### `-mbsize <megabytes>`

Set the initial database segment size in megabytes. Values below 10 or at least
100000 are rejected by the command-line parser.

If omitted, current defaults are:

* Unix-like 64-bit build: 5000 MB for the main/shared DB and 1000 MB for a
  local child DB used with `-usekb`;
* 64-bit Windows: 5000 MB main/shared and 1000 MB local child;
* 32-bit Windows: 1000 MB main/shared and 500 MB local child;
* Emscripten: 100 MB.

### `-mbnr <number>`

Select the shared-memory database number. If omitted, number `1000` is used.
Values below 1 are rejected.

Use different `-mbnr` values to keep several shared KBs available at once.

### `-print <level>`

Set output detail. The command-line default in `gkc_main()` is `10`: the result,
and the proof when one is found. A nonzero
command-line/header value is reapplied after strategy parsing, so it takes
precedence over a strategy-file `print_level` in normal CLI use.

Useful levels:

| Level | Effect |
| --- | --- |
| `0` | Suppress almost all printing. |
| `1` to `10` | The result and the proof (10 is the default). |
| `11` | Include extra proof/history detail. |
| `12` | Show run starts and strategy text. |
| `13` to `15` | Statistics and the planned runs; useful for seeing generated strategies. |
| `16` to `20` | Include final given clauses. |
| `21` to `30` | Include initial/final given clauses and derived clauses. |
| `31` to `50` | Detailed parser, active/passive, derived, and selection diagnostics. |
| `51+` | Detailed diagnostics plus internal data structure dumps. |

`Reasoner/rmain.c` chooses the `wr_set_*_printout()` helper for the level; the
helpers are in `Reasoner/rstats.c`.

## Strategy Options

### `-strategy <filename>`

Read strategy JSON from a file.

```sh
./gkc Examples/example1.txt -strategy Examples/strat.txt
```

### `-strategytext '<json>'`

Read strategy JSON directly from the command line.

```sh
./gkc Examples/example1.txt -strategytext '{"max_seconds":5,"strategy":["query_focus"],"query_preference":1}'
```

See `Doc/strategy_reference.md` for accepted keys. Unknown strategy settings
are warnings, not silently ignored.

**Which source wins.** With both `-strategy` and `-strategytext`, the file is
used and the text is ignored. The keys read before the input is parsed come
from the text, then the file, then `-addkeys`; a later source overrides an
earlier one. A key `strategies` or `arith` in a strategy overrides the options
`-strategies` and `-arith`, since it is read after the command line. A
non-zero `-print` level (the default is 10) overrides `print_level` of a
strategy, so use `-print` to choose the output detail.

### `-addkeys '<json object>'`

Add strategy keys to every run: to the top level of the strategy and to each
run of its `runs` list, also of the automatic schedule. A key that a run
already has gets the new value. A `runs` key in the object is ignored. The
option is meant for tests: for example, one key for all runs of the automatic
mode.

```sh
./gkc Examples/example1.txt -addkeys '{"max_given":100}'
```

The key `ground_block` in this object chooses the propositional block of the
automatic schedule: `0` leaves the block out, `1` (the default) puts it after
the 1 s block, and `2` gives a schedule with this block alone. See
`ground_block` in `Doc/strategy_reference.md`. The value must be a JSON
object: for another value gkc prints an error and does no search.

The keys that apply before the parsing or to the whole input are also read
from this object: the `cnf_*` keys, `presat` and `presat_min_clauses`, the
`pre_sine*` keys, `eqpre_auto`, the other `*_auto` keys and `special_block`.
So `-addkeys '{"sine_auto":0}'` gives the automatic schedule without its SInE
block.

### `-strategies VALUE`

Choose the rows of the automatic schedule: `all` uses every row; `default`
(also without the option) leaves out the 1 s rows without known proofs in
their class and the 5 s rows without known proofs in their division; `strong`
cuts more. It sets the strategy key
`strategies`. See "The order of the runs, `strategies` and the browser build"
in `Doc/strategy_reference.md` and `Doc/AUTOMATIC_SCHEDULE.md`.

```sh
./gkc Examples/example1.txt -strategies all
```

### `-arith VALUE`

Numeric instantiation for arithmetic: `auto` (also without the option), `on`
or `off`. `off` prohibits it in every run. `on` forces at least the
conservative mode 1 in every run (avatar runs excepted), also probes literals
`number = term`, and adds the schedule rows with the stronger mode 2. `auto`
probes the literals `number = term` when the input has a number and equality,
and adds the mode 2 rows when the input has a number together with arithmetic
or equality. It sets the strategy key `arith`; a key `arith` in a strategy
overrides the option. With `auto`, a single run can set
`"arith_instantiation"` 0, 1 or 2 in `-strategytext`; with `on`, 0 becomes 1. Details are in
`Doc/ARITHMETIC_INSTANTIATION.md`.

```sh
./gkc Examples/arithmetic_instantiation_product.txt -arith on
```

## Direct Input Options

### `-text '<logic text>'`

Add simple/Otter-like logic text from the command line.

```sh
./gkc -text 'p(a). -p(a).'
```

### `-jstext '<json logic text>'`

Add JSON/JSON-LD-LOGIC text from the command line.

```sh
./gkc -jstext '[{"@role":"axiom","@logic":["p","a"]},{"@question":["p","a"]}]'
```

## Output and Conversion Flags

### `-tptp`

Use TPTP/CASC-style output. `-tptp` and `-json` cannot be combined.

### `-json`

Use JSON output. `-json` and `-tptp` cannot be combined.

### `-convert`

Parse and convert input, then return without proof search. Combine with `-tptp`
or `-json` to choose the output format. Without either of them `-convert`
prints nothing; `-clausify` prints the clauses in the simple syntax.

```sh
./gkc Examples/example2.txt -convert -json
```

### `-clausify`

Parse input and convert it to clausal normal form instead of searching for a
proof. `-clausify` cannot be used with `-usekb`. The printed clauses come
after the input steps of a search: `cnf_eq_res_del`, `cnf_pure`,
`cnf_pred_elim`, `presat`, and then a top-level `eq_unfold` or `flatten_goal`
of the strategy; `ineq_split` is not applied. Above print level 15 a line
`% clausified: clauses N literals M definitions D` follows. The steps are
described in `Doc/INPUT_PROCESSING.md`.

### `-derived`

Print all derived clauses regardless of the normal `-print` level. Use with
`-parallel 0` and a single-run strategy when debugging.

```sh
./gkc problem.txt -parallel 0 -derived -strategy one_run.json
```

## Result Lines and Exit Codes

| Case | Last line (plain output) | Exit code |
|---|---|---|
| proof found | the proof, after `result: proof found` | 0 |
| all runs ended without a proof | `result: proof not found.` (`{"result": "proof not found"}` with `-json`, `% SZS status GaveUp` with `-tptp`) | 0 |
| the time limit `-seconds` ended the search | `{"result": "time limit, proof not found"}` (also without `-json`; `% SZS status Timeout` with `-tptp`) | 1 |
| syntax error, missing file, wrong option | a JSON line `{"error": ...}` (with `-tptp` also `% SZS status InputError`) | 1 |

A script should test the last line, not only the exit code: a search that
ends without a proof before the time limit exits with 0.

## Shared-Memory Workflow

A typical KB workflow is:

```sh
./gkc -readkb Examples/steam_kb.txt -mbsize 1000 -mbnr 1000
./gkc -usekb Examples/steam_query.txt -mbnr 1000 -parallel 0
./gkc -writekb steam.dump -mbnr 1000
./gkc -deletekb -mbnr 1000
./gkc -loadkb steam.dump -mbnr 1000
```

For implementation details and hazards, read `Doc/SHARED_MEMORY.md`.
