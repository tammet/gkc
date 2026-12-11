#!/bin/bash
# Test/schedule/run.sh MODE: the tables agree with their header (gen.py
# --check), and the schedule from the tables agrees with the one of the old
# code on the grid of schedgrid.c by MODE (exact, norepeat or sameset; see
# schedgrid.c), for the native and the browser build. Run from the gkc root.
set -e
mode=${1:-norepeat}
python3 Reasoner/schedule/gen.py --check
for web in "" "-D__EMSCRIPTEN__"; do
  gcc -O2 $web -IReasoner -ITest/schedule Test/schedule/schedgrid.c Reasoner/makeguide.c Test/schedule/old_writer.c -o /tmp/schedgrid.$$
  echo "build ${web:-native}:"
  /tmp/schedgrid.$$ $mode || { rm -f /tmp/schedgrid.$$; exit 1; }
  rm -f /tmp/schedgrid.$$
done
