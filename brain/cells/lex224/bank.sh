#!/usr/bin/env bash
# Makes rom/lex224.bank and rom/lex224xl.bank, what the cell plays, out of the ROMs in rom/: Cineol-X's importer
# runs each unit's firmware, moves its controls and writes down what it makes of the programs. The XL's
# takes some four minutes, so the banks stay beside the ROMs (ignored by git as they are) and are made once.
#   bank.sh 224|xl [CXX]
set -euo pipefail
cd "$(dirname "$0")"
unit=$1 cxx=${2:-g++}
case $unit in
    224) tool=extract_bank bank=lex224.bank roms=l224_v44_ sources="native-hall/import/bank_import.cpp" ;;
    xl) tool=extract_xl bank=lex224xl.bank roms=l224xl_v821_ sources="native-hall/import/xl_import.cpp native-hall/import/bank_import.cpp" ;;
    *) echo "usage: $0 224|xl [CXX]" >&2; exit 2 ;;
esac
[ -s "rom/$bank" ] && [ -z "$(find rom -name "$roms*" -newer "rom/$bank")" ] && { touch "rom/$bank"; exit 0; }
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir "$work/rom"
cp rom/"$roms"*.bin "$work/rom/"
cp -r upstream/deps/reflexion "$work/reflexion"
rm -f "$work/reflexion/.git"
patch -s -p1 -d "$work/reflexion" < upstream/patches/reflexion-scheduler.patch   # as upstream's prepare_dependency.py
(cd upstream && $cxx -std=c++20 -O2 -w -ffp-contract=off -include cmath -I"$work/reflexion" -o "$work/$tool" "native-hall/tools/$tool.cpp" $sources native-hall/core/hall.cpp)
echo "lex224: running the firmware for $bank (the XL's takes some four minutes)"
(cd "$work" && "./$tool" rom made.bank > log) || { tail -5 "$work/log" >&2; exit 1; }
cp "$work/made.bank" "rom/$bank.new"
mv "rom/$bank.new" "rom/$bank"
