#!/usr/bin/env bash
# make.sh [sch|all] -- the 16x16 jack board from its two generators, checked.
#   sch   the schematic, the parts list and their checks only
#   all   also the board: placed, routed (Freerouting), checked, and the fabrication files (default)
# Needs KiCad 10 with its Python module, and Freerouting (FREEROUTING=/path/to/freerouting.jar).
set -euo pipefail
cd "$(dirname "$0")"
P=twonk_io16
FREEROUTING=${FREEROUTING:-$HOME/freerouting/freerouting.jar}
mkdir -p build
python3 gen_sch.py
kicad-cli sch erc --severity-all --exit-code-violations -o build/erc.txt $P.kicad_sch
kicad-cli sch export netlist -o build/io16.net $P.kicad_sch > /dev/null
python3 check_net.py build/io16.net
kicad-cli sch export pdf -o $P.pdf $P.kicad_sch > /dev/null
[ "${1:-all}" = sch ] && exit 0

rm -f build/io16.ses $P.kicad_pcb
python3 gen_pcb.py place
java -Djava.awt.headless=true -jar "$FREEROUTING" --gui.enabled=false -de build/io16.dsn -do build/io16.ses -mp 30 > build/route.log 2>&1 \
    || { tail -20 build/route.log; exit 1; }
python3 gen_pcb.py finish
kicad-cli pcb drc --schematic-parity --severity-all --exit-code-violations -o build/drc.txt $P.kicad_pcb
rm -rf fab && mkdir fab
kicad-cli pcb export gerbers -o fab/ -l F.Cu,B.Cu,F.Mask,B.Mask,F.Silkscreen,B.Silkscreen,F.Paste,Edge.Cuts $P.kicad_pcb > /dev/null
kicad-cli pcb export drill -o fab/ --excellon-separate-th $P.kicad_pcb > /dev/null
(cd fab && rm -f ../${P}_gerbers.zip && zip -q ../${P}_gerbers.zip ./*)
rm -rf fab
echo "done: $P.kicad_pcb, ${P}_gerbers.zip"
