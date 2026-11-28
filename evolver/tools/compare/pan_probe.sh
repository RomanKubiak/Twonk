#!/bin/sh
# the model under pan_out / pan_mod's settings: "value  L ...  R ..."
cd "$(dirname "$0")"
run() {
python3 -c "
import evo_compare as e
p=e.base_program(**dict(e.PAN_BASE, **{$1})); open('/tmp/pan.hex','w').write(' '.join('%02X'%b for b in p))"
echo "$2  L $(/tmp/probe /tmp/pan.hex 48 | cut -d' ' -f1)   R $(PROBE_RIGHT=1 /tmp/probe /tmp/pan.hex 48 | cut -d' ' -f1)"
}
for v in 0 1 2 3 4 5 6; do run "'Output Pan':$v" "out $v"; done
for op in 3 0; do for a in 0 33 66 99 132 165 198; do run "'Output Pan':$op,'Velocity Destination':25,'Velocity Amount':$a" "mod $op $a"; done; done
