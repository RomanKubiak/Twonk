#!/bin/sh
# The rack's Faust modules as C++, one header each beside its .dsp: run this after changing one, and commit both.
# Wants the program faust (apt install faust), or its path in FAUST.
cd "$(dirname "$0")" || exit 1
for f in *.dsp; do
    name=${f%.dsp}
    "${FAUST:-faust}" -lang cpp -single -os -ec -cn "Faust_$name" "$f" -o "$name.hpp" || exit 1
done
