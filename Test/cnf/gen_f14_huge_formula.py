#!/usr/bin/env python3
"""Writes Test/cnf/f14_huge_formula_unsat.p: one axiom of more than 120000 list cells, with an existential
(a Skolem function) and equivalences in a disjunction (definitions of cnf_naming). Its clausification
needs less than 1e9 bytes, so it stays in the pool of the input (CNF_HUGE_POOL_BYTES of
Builtparser/dbparse.c); the rows check its clause counts and a proof with a definition step.
Usage: python3 Test/cnf/gen_f14_huge_formula.py > Test/cnf/f14_huge_formula_unsat.p"""
N = 25000
conj = ' & '.join(f'q{i}(X)' for i in range(1, N + 1))
print('% Test/cnf: one formula of more than 120000 list cells (written by gen_f14_huge_formula.py),')
print('% with a Skolem function and definitions of cnf_naming. Unsatisfiable.')
print(f'fof(big,axiom, ![X]: (p(X) => ((?[Y]: (r(X,Y) & ((s(X) <=> t(Y)) | (s(Y) <=> t(X))))) & {conj}))).')
print('fof(pa,axiom, p(a)).')
print(f'fof(goal,conjecture, q{N}(a)).')
