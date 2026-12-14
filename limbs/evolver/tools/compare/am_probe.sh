#!/bin/sh
# the model under audio_mod2's settings: cutoff amount -> L and R "rms freq centroid crest"
cd "$(dirname "$0")"
for cut in ${CUTS:-30 60 90}; do for a in 0 25 50 75 100; do
python3 -c "
import evo_compare as e
p=e.base_program(**dict(e.AUDIO_MOD, **{'Key Off / Transpose':1,'Filter Frequency':$cut})); p[e.NUM['Filter Audio Mod']]=$a
open('/tmp/am.hex','w').write(' '.join('%02X'%b for b in p))"
echo "$cut $a  L $(/tmp/probe /tmp/am.hex 48)   R $(PROBE_RIGHT=1 /tmp/probe /tmp/am.hex 48)"
done; done
