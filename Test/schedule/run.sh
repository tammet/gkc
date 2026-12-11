#!/bin/bash
# Test/schedule/run.sh: the tables agree with their header (gen.py --check),
# and the schedule from the tables agrees with the one of the old code on the
# grid of schedgrid.c (see the modes there): the native build by MODE (default
# sameset), the native build with compactstrats and the browser build by the
# mode subset, and both builds with and without compactstrats by the mode
# compact. Run from the gkc root.
set -e
mode=${1:-sameset}
python3 Reasoner/schedule/gen.py --check
for test in "native $mode nocompact" "native subset compact" "native compact -" "-D__EMSCRIPTEN__ subset compact" "-D__EMSCRIPTEN__ compact -"; do
  set -- $test
  web=$1; [ "$web" = native ] && web=""
  gcc -O2 $web -IReasoner -ITest/schedule Test/schedule/schedgrid.c Reasoner/makeguide.c Test/schedule/old_writer.c -o /tmp/schedgrid.$$
  echo "build ${web:-native}, mode $2, $3:"
  /tmp/schedgrid.$$ $2 $3 || { rm -f /tmp/schedgrid.$$; exit 1; }
  rm -f /tmp/schedgrid.$$
done
