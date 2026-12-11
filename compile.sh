#!/bin/sh

# Alternative to gkc compilation with the makefile: just run 

# Note: 
# * uses pre-built parser in the Builtparser folder, not the bison/flex combo
# * configuration is set in config.h

# First set and check the C compiler to be used

[ -z "$CC" ] && CC="gcc"

if [ -z "$(which $CC 2>/dev/null)" ]; then
    echo "Error: No compiler found"
    exit 1
fi

# Note: 
# * the -static flag is for static linking, can be safely removed
# * -flto=auto: link-time optimization lets the compiler inline small
#   functions across source files (about 9% less CPU time on the speed set);
#   remove it if the compiler or linker lacks LTO support
# * optionally add other switches, like -pg switch for profiling:

# PicoSAT (Picosat/, MIT licence) is compiled on its own, with the flags E uses:
# -DTRACE keeps the trace code that the clausal core needs, -DNDEBUG drops its asserts

${CC} -O3 -DTRACE -DNDEBUG -c -o Picosat/picosat.o Picosat/picosat.c || exit 1

${CC} -O3 -flto=auto -Wall -Wmissing-field-initializers -static -o gkc \
  Main/gkc.c \
  Db/dbmem.c \
  Db/dballoc.c Db/dbdata.c Db/dblock.c Db/dbindex.c Db/dbdump.c  \
  Db/dblog.c Db/dbhash.c Db/dbcompare.c Db/dbquery.c Db/dbutil.c Db/dbmpool.c \
  Db/dbjson.c Db/dbschema.c \
  json/yajl_all.c \
  cjson/cjson.c \
  Reasoner/build.c Reasoner/arithinst.c Reasoner/clstore.c  Reasoner/clterm.c  Reasoner/derive.c Reasoner/instgen.c  \
  Reasoner/glb.c  Reasoner/mem.c  \
  Reasoner/printerrutils.c  Reasoner/rgenloop.c  Reasoner/rmain.c Reasoner/rstats.c  Reasoner/subsume.c Reasoner/cutindex.c  Reasoner/termindex.c  Reasoner/unify.c \
  Reasoner/resolve.c Reasoner/simp.c Reasoner/strat.c Reasoner/order.c Reasoner/rewrite.c Reasoner/gjoin.c Reasoner/history.c Reasoner/histprint.c \
  Reasoner/prob.c Reasoner/hash.c \
  Reasoner/clmeta.c Reasoner/guide.c  Reasoner/propagate.c Reasoner/backdemod.c Reasoner/init.c \
  Reasoner/analyze.c Reasoner/cnfsimp.c Reasoner/sine.c Reasoner/chains.c Reasoner/prop.c Reasoner/groundmatch.c Reasoner/makeguide.c\
  Reasoner/avatar.c Reasoner/avatarproof.c Reasoner/satsolver.c Reasoner/groundsat.c Reasoner/conjweight.c Reasoner/eqpreproc.c Picosat/picosat.o \
  Printer/dbotterprint.c \
  Builtparser/dbotter.tab.c  Builtparser/dbotter.yy.c  Builtparser/dbparse.c  Builtparser/dbprolog.tab.c \
  Builtparser/dbprolog.yy.c Builtparser/dbclausify.c Builtparser/jsparse.c \
  -lm  

# Note: for a simple overview of available warning flags see
# https://fastcompression.blogspot.com/2019/01/compiler-warnings.html
# like
# -Wall -Wextra -Wcast-qual -Wcast-align -Wstrict-aliasing -Wpointer-arith -Winit-self 
# -Wshadow -Wswitch-enum -Wstrict-prototypes -Wmissing-prototypes -Wredundant-decls
# -Wfloat-equal -Wundef -Wvla -Wdeclaration-after-statement -Wc++-compat
