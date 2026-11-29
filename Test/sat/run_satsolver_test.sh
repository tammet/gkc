#!/bin/sh
# The unit test of Reasoner/satsolver.c (the interface of gkc to PicoSAT).
# Run from the gkc folder: sh Test/sat/run_satsolver_test.sh
# PicoSAT is compiled with the flags of the gkc build (compile.sh): -DTRACE
# keeps the trace code that the clausal core needs, -DNDEBUG drops its asserts.

[ -z "$CC" ] && CC="gcc"
OUT=${TMPDIR:-/tmp}/gkc_satsolver_test_$$
${CC} -O2 -DTRACE -DNDEBUG -c -o $OUT.picosat.o Picosat/picosat.c || exit 1
${CC} -O2 -Wall -o $OUT Test/sat/satsolver_test.c Reasoner/satsolver.c $OUT.picosat.o || exit 1
$OUT
res=$?
rm -f $OUT $OUT.picosat.o
exit $res
