#!/bin/sh
# The unit test of the bound check of Reasoner/makeguide.c (make_guide_add_keys,
# the runs of eqpre_auto). Run from the gkc folder: sh Test/eqpre/run_guide_bound_test.sh

[ -z "$CC" ] && CC="gcc"
OUT=${TMPDIR:-/tmp}/gkc_guide_bound_test_$$
${CC} -O2 -Wall -o $OUT Test/eqpre/guide_bound_test.c || exit 1
$OUT
res=$?
rm -f $OUT
exit $res
