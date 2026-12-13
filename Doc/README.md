# GKC documentation map

The top-level [`README.md`](../README.md) is the compact user manual and
[`Examples/README.md`](../Examples/README.md) is the tutorial. This directory
contains maintained references and implementation documentation.

## Where to start

| You want to | Read |
| --- | --- |
| know what gkc does, how well it performs and how to call it | the top-level [`README.md`](../README.md) |
| learn the input languages and the output by examples | [`Examples/README.md`](../Examples/README.md) |
| find the options of the command line | [`cli_reference.md`](cli_reference.md) |
| find a strategy key, its values and its default | [`strategy_reference.md`](strategy_reference.md) (search it for the key name) |
| understand what the automatic mode runs and why | [`AUTOMATIC_SCHEDULE.md`](AUTOMATIC_SCHEDULE.md), then [`STRATEGIES_AND_HEURISTICS_DEV.md`](STRATEGIES_AND_HEURISTICS_DEV.md) |
| understand one method (ground methods, AVATAR, unit cuts, demodulation, input steps) | its document in the table "Current code documentation" below; each one also gives the measured effect of the method |
| change the code | [`ARCHITECTURE.md`](ARCHITECTURE.md), then [`DEVELOPMENT_GUIDE.md`](DEVELOPMENT_GUIDE.md) |

A program or a language model that helps a user choose keys can rely on
`strategy_reference.md`: it lists the keys that the code reads, with the
values, the default and whether the automatic schedule uses the key.

## User and format references

| Document | Purpose |
| --- | --- |
| [`cli_reference.md`](cli_reference.md) | Commands, flags, limits, input dispatch, conversion, and shared-KB workflows. |
| [`strategy_reference.md`](strategy_reference.md) | Strategy JSON structure, automatic portfolios, queue/limit controls, and arithmetic-instantiation settings. |
| [`json_ld_logic.md`](json_ld_logic.md) | JSON/JSON-LD-LOGIC input syntax and logical representation. |
| [`OUTPUT_FORMATS.md`](OUTPUT_FORMATS.md) | The result lines, the plain, JSON and TPTP proofs, the SZS status lines, and the outputs of the conversions. |

## Current code documentation

| Document | Purpose |
| --- | --- |
| [`ARCHITECTURE.md`](ARCHITECTURE.md) | Source map and end-to-end parser, strategy, search, inference, history, and shared-memory flow. |
| [`INPUT_PROCESSING.md`](INPUT_PROCESSING.md) | The steps from the parsed input to the clauses of a run: selection, clausification, input simplifications, goal transformations, weights. |
| [`SEARCH_AND_DERIVATION_PIPELINE.md`](SEARCH_AND_DERIVATION_PIPELINE.md) | Step-by-step given-clause loop, multi-queue selection, simplification, activation, and derived-clause pipeline. |
| [`DEVELOPMENT_GUIDE.md`](DEVELOPMENT_GUIDE.md) | Practical change patterns, test commands, and review checklists. |
| [`DATA_REPRESENTATION.md`](DATA_REPRESENTATION.md) | Encoded values, records, clauses, terms, vectors, histories, queues, and run state. |
| [`TERM_MATCHING.md`](TERM_MATCHING.md) | Equality, matching, unification, varbanks, varstack, canonical term walking, and subsumption. |
| [`INDEXES_AND_CUTS.md`](INDEXES_AND_CUTS.md) | The indexes (hash lists, unit tables, discrimination trees), the unit cuts, the strong and double cut, and forward and backward demodulation. |
| [`SHARED_MEMORY.md`](SHARED_MEMORY.md) | Persistent KB segments, local query allocation, and read-only ownership rules. |
| [`PERFORMANCE_AND_PARALLELISM.md`](PERFORMANCE_AND_PARALLELISM.md) | `fork()` worker pool, memory arenas, clause lifetimes, hot-path efficiency rules, and profiling. |
| [`STRATEGIES_AND_HEURISTICS_DEV.md`](STRATEGIES_AND_HEURISTICS_DEV.md) | Problem analysis, portfolio scheduling, clause weighting, multi-queue selection, literal selection, ordering, and completeness rules. |
| [`AUTOMATIC_SCHEDULE.md`](AUTOMATIC_SCHEDULE.md) | How the automatic schedule is built from the tables of `Reasoner/schedule/`, how to change it, and how to look at a schedule. |
| [`GROUND_METHODS.md`](GROUND_METHODS.md) | The ground and propositional methods: the grounder, the SAT step, matching, congruence closure, Inst-Gen, the block in the schedule, and their proofs. |
| [`AVATAR_AND_SPLITTING.md`](AVATAR_AND_SPLITTING.md) | AVATAR with its SAT side and supports, splitting by new predicates, and their proofs. |
| [`ARITHMETIC_INSTANTIATION.md`](ARITHMETIC_INSTANTIATION.md) | Current bounded numeric-instantiation algorithm, gates, limits, history, memory, and tests. |

Regression inputs belong under [`Test/`](../Test/); only compact teaching
examples belong under [`Examples/`](../Examples/). The arithmetic acceptance
suite is documented in [`Test/arithmetic/README.md`](../Test/arithmetic/README.md).

Documents for GK's confidence/default reasoning and GK-only input languages
belong in `/opt/gk/Doc`, not in this directory.

Working plans and design scratchpads belong under the development folder
`Dev/Plan/`, which is not in Git, and are not maintained documentation.
