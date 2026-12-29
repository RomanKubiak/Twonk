#!/bin/sh
# programs/*.spn as programs.inc, the programs of the FV-1 that are built in: run this after changing one, and commit both.
# Their order is kept in sessions: add at the end.
cd "$(dirname "$0")" || exit 1
to=$(mktemp -d) || exit 1
g++ -std=c++20 -O1 -isystem upstream make.cpp upstream/engine.cpp upstream/spinasm.cpp -o "$to/make" -lpthread && "$to/make" programs/*.spn > "$to/inc" && cp "$to/inc" programs.inc
r=$?
rm -r "$to"
exit $r
