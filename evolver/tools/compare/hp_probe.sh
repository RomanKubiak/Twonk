#!/bin/sh
# the model's level (dB) under the highpass tests' settings: "label value dB centroid"
cd "$(dirname "$0")"
run() {   # $1 python dict of settings, $2 label
python3 -c "
import evo_compare as e
p=e.base_program(**{$1}); open('/tmp/hp.hex','w').write(' '.join('%02X'%b for b in p))"
echo "$2 $(/tmp/probe /tmp/hp.hex 48 | cut -d' ' -f1,3)"
}
L="'Key Off / Transpose':1,'Osc 2 Level':0,'Env 3 Attack':0,'Env 3 Decay':0,'Env 3 Sustain':100"
for v in 0 1 2 3 4 5 6 7 8 9 10 11 12; do run "$L,'Highpass Filter':$v" "static $v"; done
for a in 0 1 2 3 5 7 10 15 20; do run "$L,'Highpass Filter':1,'Env 3 Destination':23,'Env 3 Amount':$((99+a))" "env1 $a"; done
for a in 0 1 3 5 7 10 15 20; do run "$L,'Highpass Filter':20,'Env 3 Destination':23,'Env 3 Amount':$((99+a))" "env20 $a"; done
for a in 0 5 10 20 35 50 75 99; do run "$L,'Highpass Filter':1,'Env 3 Destination':23,'Env 3 Amount':$((99+a))" "hpmod $a"; done
for v in 0 11 22 33 44 55 66 77 88 99; do run "'Osc 1 Frequency':0,'Osc 2 Frequency':0,'Highpass Filter':$v" "wide $v"; done
