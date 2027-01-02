"""What the sound examples of the manual play. sounds.py renders them; render.cpp says what a line of a score can be.

An example: its name (the file's), the page and the heading it stands under, its cell's page if it has one, a title and a
line under it, the tempo, and its parts, one after the other. A part: its label, its seconds, and the score's lines.
Only phrases and patterns are played, never a single raw sound of a machine whose memory is somebody's.
"""
import os, re

SRC = os.path.realpath(os.path.join(os.path.dirname(__file__), '..', '..', 'src'))
EXAMPLES = []
NOTE = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}
BOOT = 6.0   # seconds a machine that runs its own software gets to start


def key(name):
    m = re.fullmatch(r'([A-G])([#b]?)(-?\d)', name)
    return NOTE[m[1]] + {'#': 1, 'b': -1, '': 0}[m[2]] + 12 * (int(m[3]) + 1)


def notes(text, gate=0.9, velocity=100, start=0.0):
    """'C3 0.5, E3+G3 1, - 0.5, A3! 1': notes one after the other with their beats; - is a rest, ! louder, + together, ~ tied over."""
    out, at = [], start
    for item in text.split(','):
        what, beats = item.split()
        loud, tied = '!' in what, '~' in what
        for k in [] if what == '-' else what.strip('!~').split('+'):
            out.append(f'note {at:.4f} {float(beats) * (1.08 if tied else gate):.4f} {key(k)} {min(127, velocity + 25) if loud else velocity}')
        at += float(beats)
    return out


def beats(hits, bars, swing=0.0):
    """{key: 'x..o'}: sixteenths, X loud, x, o soft; each line goes round for so many bars."""
    out = []
    for k, line in hits.items():
        line = line.replace(' ', '')
        for i in range(16 * bars):
            c = line[i % len(line)]
            if c in 'Xxo':
                out.append(f'note {i / 4 + (swing / 4 if i % 2 else 0):.4f} 0.2 {k} {dict(X=127, x=100, o=55)[c]}')
    return out


def sets(**v):
    return [f'set {k.rstrip("_").replace("__", ".")} {x}' for k, x in v.items()]


def preset(folder, name, skip=()):
    """The values of a preset out of an insert's presets.txt."""
    out, there, found = [], False, False   # a preset without values is the effect as it starts
    for line in open(os.path.join(SRC, 'MIXER', folder, 'presets.txt'), encoding='utf-8'):
        line = line.strip()
        if line.startswith('preset '):
            there = line[7:] == name
            found |= there
        elif there and line and line[0] != '#' and line.split()[0] not in skip:
            out.append('set ' + line)
    if not found:
        raise SystemExit(f'{folder}: no preset {name}')
    return out


def lua(path, name):
    """The values of a preset out of a presets.lua, "id=value ..."."""
    for line in open(os.path.join(SRC, path), encoding='utf-8'):
        if line.lstrip().startswith(f'{{ "{name}"'):
            return ['set ' + w.lstrip('!').replace('=', ' ') for w in re.findall(r'"([^"]*)"', line)[-1].split()]
    raise SystemExit(f'{path}: no preset {name}')


def patch(name):
    for line in open(os.path.join(SRC, '99E/MODULAR/patches.lua'), encoding='utf-8'):
        if line.startswith(f'{{ "{name}"'):
            return ['patch ' + re.findall(r'"([^"]*)"', line)[-1]]
    raise SystemExit('no patch ' + name)


def example(name, page, heading, title, line, tempo, *parts, cell=None):
    EXAMPLES.append(dict(name=name, page=page, heading=heading, title=title, line=line, tempo=tempo, parts=parts, cell=cell))


# ---- what the effects are fed: each is a short loop of four seconds or so, played by the instrument itself --------------

KIT = ['play drums -', 'voice 0 BASIC/PUNCH KICK', 'voice 1 BASIC/SNARE', 'voice 2 BASIC/CLOSED HAT', 'voice 3 BASIC/OPEN HAT', 'voice 4 BASIC/RIM', 'voice 5 BASIC/LOW TOM']
GROOVE = {0: 'X..x..x...X.....X..x..x...X...x.', 1: '....X.......X..o....X..o....X...', 2: 'x.o.x.o.x.o.x.o.x.o.x.o.x.o.x...', 3: '..............................x.', 4: '......o.......................o.', 5: '...........................x.x..'}
DRY = {
    'kit': (120, 4.0, KIT + beats(GROOVE, 2)),
    'riff': (120, 4.0, ['play acid proone'] + sets(cutoff=0.62, res=0.1, fenv=0.3, bfreq=0.515) + notes(
        'A1 .5, A2 .25, A1 .25, C2 .5, A1 .25, G2 .25, A1 .5, E2 .25, G2 .25, A2 .5, G1 .5, A1 .5, A2 .25, A1 .25, D2 .5, C2 .25, A2 .25, G1 .5, G2 .25, B1 .25, E2 .5, E1 .5', 0.8)),
    'pad': (120, 6.0, ['play cell pro600'] + lua('POLY/PRO600/presets.lua', 'WARM PAD') + notes('A2+E3+C4+G4 4, F2+C3+A3+E4 4, G2+D3+B3+D4 3.6', 0.98)),
    'stabs': (120, 4.0, ['play cell pro600'] + lua('POLY/PRO600/presets.lua', 'STAB') + notes('A3+C4+E4+G4 .5, - 1, A3+C4+E4+G4 .25, - 2.25, F3+A3+C4+E4 .5, - 1, G3+B3+D4 .25, - 2.25', 0.7)),
    'keys': (100, 4.8, ['play cell dexed', 'set program 87'] + notes('D3+A3 .02, F4 .02, C5 1.46, E4 .5, G4 .5, A4 1, D4+G3 .5, B3 .02, F4 .98, E4+C3+G3 2.5', 1.3, 88)),
    'guitar': (100, 4.8, ['play cell dexed', 'set program 48'] + notes('E2+B2 .03, E3 .03, G3 .03, B3 1.41, E3 .5, G2+D3 .03, G3 .03, B3 .94, A2+E3 .03, A3 .03, C4 .03, E4 1.41, D4 .5, B3 2', 2.0, 105)),
    'lead': (100, 4.8, ['play acid proone'] + sets(cutoff=0.5, res=0.2, fenv=0.4, glide=0.12, bfreq=0.512, ar=0.35) + notes('E4 1, G4 .5, A4 .5, C5 1.5, B4 .5, A4 .5, G4 .5, E4 3', 0.95)),
    'voice': (100, 4.8, ['play acid lama', 'preset LA LA LAND'] + sets(choir=0, chorus=0) + notes('E4 1, G4 .5, A4 .5, B4 1, A4 .5, G4 .5, E4 1, D4 .5, E4 2.5', 0.92)),
    'mix': (120, 4.0, None),   # the kit and the riff together: sounds.py adds them
}


def effect(cell, heading, title, line, dry, folder, name, *more, lead=1.0, tail=1.5, rounds=2):
    """The loop as it is, then through the effect twice and its tail."""
    tempo, seconds, _ = DRY[dry]
    values = preset(folder, name) if name else []
    example('fx-' + cell, 'inserts', heading, title, line, tempo,
            dict(label='DRY', dry=dry, seconds=seconds, score=None),
            dict(label='WITH IT', dry=dry, rounds=rounds, seconds=seconds * rounds + tail, lead=lead, score=[f'play cell {cell}'] + values + list(more)), cell=cell)


effect('filter', 'FILTER', 'FILTER', 'the ladder, its cutoff turned up and down', 'riff', 'FILTER', 'Ladder Squelch', 'set cutoff 0.2', 'ramp 8 cutoff 0.75', 'ramp 16 cutoff 0.25')
effect('eq', 'EQ', 'EQ', 'Small Speaker', 'mix', 'EQ', 'Small Speaker')
effect('pulteq', 'PULTEQ', 'PULTEQ', 'The Low Trick', 'mix', 'PULTEQ', 'The Low Trick')
effect('openfilter', 'OPENFILTER', 'OPENFILTER', '303 Vowel', 'riff', 'OPENFILTER', '303 Vowel')
effect('sher', 'SHER', 'SHER', 'Break Pump', 'kit', 'SHER', 'BREAK PUMP')
effect('comp', 'COMP', 'COMP', 'Pumping', 'kit', 'COMP', 'Pumping')
effect('stardust_lpd', 'STARDUST', 'STARDUST', 'Crushed Bands', 'mix', 'STARDUST_LPD', 'Crushed Bands')
effect('tube2k2m', '2K2M', '2K2M', 'Drum Bus Grit', 'kit', 'TUBE2K2M', 'Drum Bus Grit')
effect('comp3630', '3630', '3630', 'Drum Smash', 'kit', 'COMP3630', 'Drum Smash')
effect('bbe362', 'BBE 362', 'BBE 362', 'Loudness Smile', 'mix', 'BBE362', 'Loudness Smile')
effect('riot', 'RIOT', 'RIOT', 'Break Smasher', 'kit', 'RIOT', 'Break Smasher')
effect('fcomp', 'FCOMP', 'FCOMP', 'FET 76 All Buttons Room', 'kit', 'FCOMP', 'FET 76 All Buttons Room')
effect('endless', 'ENDLESS', 'ENDLESS', 'Long Lead on a guitar', 'guitar', 'ENDLESS', 'Long Lead', rounds=1, tail=5.0)
effect('drive', 'DRIVE', 'DRIVE', 'Muff Wall on a guitar', 'guitar', 'DRIVE', 'Muff Wall', rounds=1, tail=1.0)
effect('openrig', 'OPENRIG', 'OPENRIG', 'Tight Metal on a guitar', 'guitar', 'OPENRIG', 'Tight Metal', rounds=1, tail=1.0)
effect('tube2k2drive', '2K2DRIVE', '2K2DRIVE', 'Crunch', 'riff', 'TUBE2K2DRIVE', 'Crunch')
effect('metasonix', 'METASONIX', 'METASONIX', 'TX-2 Ream Scream', 'riff', 'METASONIX', 'TX-2 Ream Scream', 'set outputs 1')
effect('vacmod', 'VACMOD', 'VACMOD', 'Bell Ring on electric piano', 'keys', 'VACMOD', 'Bell Ring', rounds=1)
effect('ps101', 'PS-101', 'PS-101', 'Tape Flange Sweep', 'pad', 'PS101', 'Tape Flange Sweep', rounds=1)
effect('choruz', 'CHORUZ', 'CHORUZ', 'Talking Flanger', 'stabs', 'CHORUZ', 'Talking Flanger')
effect('dingdong', 'DING DONG', 'DING DONG', 'Church Bells on electric piano', 'keys', 'DINGDONG', 'Church Bells', rounds=1)
effect('plate', 'REVERB', 'REVERB', 'Cathedral', 'voice', 'PLATE', 'Cathedral', rounds=1, tail=4.0)
effect('bbd', 'BBD', 'BBD', 'Juno-106 Chorus I+II', 'pad', 'BBD', 'Juno-106 Chorus I+II', rounds=1)
effect('spring', 'SPRING', 'SPRING', 'Surf Drip on a guitar', 'guitar', 'SPRING', 'Surf Drip', rounds=1, tail=3.0)
effect('quadraverb', 'QUADRAVERB', 'QUADRAVERB', 'its first program: EQ, chorus, delay and reverb', 'keys', 'QUADRAVERB', '00 EQ+CRS+DLY+RVB', rounds=1, tail=4.0, lead=BOOT)
effect('lex224', 'LEX 224', 'LEX 224', '07 Concert Hall', 'stabs', 'LEX224', '07 CONCERT HALL', 'set mix 0.65', rounds=1, tail=5.0, lead=BOOT)
effect('delay', 'DELAY', 'DELAY', 'Dub Echo', 'stabs', 'DELAY', 'Dub Echo', tail=3.0)
effect('tresonator', 'T-RESONATOR', 'T-RESONATOR', 'Filters Talking', 'kit', 'TRESONATOR', 'Filters Talking')
effect('resonator', 'RESONATOR', 'RESONATOR', 'Glass Marimba, struck by drums', 'kit', 'RESONATOR', 'Glass Marimba')
effect('comb', 'COMB', 'COMB', 'Tuned E3 Drone', 'kit', 'COMB', 'Tuned E3 Drone')
effect('alienator', 'ALIENATOR', 'ALIENATOR', 'Stepped Rate', 'mix', 'ALIENATOR', 'Stepped Rate')
effect('drop', 'DROP', 'DROP', 'Octave Down on a guitar', 'guitar', 'DROP', 'Octave Down', rounds=1, tail=1.0)
effect('grains', 'GRAINS', 'GRAINS', 'Octave Shimmer', 'keys', 'GRAINS', 'Octave Shimmer', rounds=1, tail=4.0)
effect('glitch', 'GLITCH', 'GLITCH', 'Slice Salad', 'mix', 'GLITCH', 'Slice Salad')

# ---- ACID ---------------------------------------------------------------------------------------------------------------

LINE = [('A', 0, 1, 0, 1), ('A', 0, 0, 0, 1), ('C', 1, 0, 1, 1), ('A', 0, 0, 0, 0), ('A', 1, 1, 0, 1), ('G', 0, 0, 1, 1), ('A', 0, 0, 0, 1), ('E', 0, 0, 0, 1),
        ('A', 0, 0, 0, 1), ('A', 0, 0, 0, 0), ('D', 1, 1, 1, 1), ('C', 1, 0, 0, 1), ('A', 0, 0, 0, 1), ('A', 1, 0, 1, 1), ('G', 1, 1, 0, 1), ('E', 0, 0, 0, 1)]
example('acid-303', 'acid', 'The 303s', 'TB-303', 'a pattern while CUTOFF and ENV MOD turn', 130,
        dict(label='', seconds=14.0, score=['play tb303 -', 'set reso 0.85', 'set accent 0.8', 'set cutoff 0.15', 'set envmod 0.35', 'set decay 0.3'] + [f'step {i} {NOTE[n]} {o} {a} {s} {g}' for i, (n, o, a, s, g) in enumerate(LINE)]
             + ['ramp 16 cutoff 0.6', 'ramp 24 cutoff 0.75', 'ramp 30 cutoff 0.3', 'ramp 12 envmod 0.4', 'ramp 24 envmod 0.8', 'ramp 16 overdrive 0', 'ramp 28 overdrive 0.6']))
example('acid-mc202', 'acid', 'The MC-202', 'MC-202', 'square and sub, gliding', 120,
        dict(label='', seconds=10.0, score=['play mc202 -'] + sets(saw=0.5, pulse=0.6, sub=0.7, freq=0.3, res=0.55, env=0.5, d=0.4, s=0.1, pwsrc=0, porta=0.15) + ['ramp 16 freq 0.5']
             + notes(','.join(['D2 .5, D2 .25, D3 .25, F2 .5, D2 .5, A2 .25, G2 .25, D2 .5, C2 .5, C3 .5'] * 5), 0.8)))
example('acid-proone', 'acid', 'PRO-ONE', 'PRO-ONE', 'a bass, then a lead with the oscillators in sync', 110,
        dict(label='BASS', seconds=5.0, score=['play acid proone'] + sets(cutoff=0.25, res=0.3, fenv=0.62, fd=0.35, bfreq=0.514) + notes('E1 .5, E1 .25, E2 .25, G1 .5, E1 .25, D2 .25, E1 .5, B1 .5, A1 .5, G1 .5, E1 .5, E1 .25, E2 .25, G1 .5, D1 .5, E1 2', 0.8)),
        dict(label='LEAD', seconds=6.5, score=['play acid proone'] + sets(async_=1, menv=0.4, dafreq=2, cutoff=0.6, fenv=0.4, fd=0.6, aoct=2, boct=2, glide=0.1, ar=0.4) + notes('B3 1, D4 .5, E4 1, G4 .5, F#4 .5, D4 .5, E4 3, B3 .5, D4 .5, E4 3', 0.95)), cell='proone')
example('acid-wasp', 'acid', 'WASP', 'WASP', 'its dirty filter at work', 118,
        dict(label='', seconds=9.0, score=['play acid wasp'] + sets(wave2=2, freq=0.22, q=0.8, fenv=0.8, flfo=0.6, lfofreq=0.4, ed=0.45) + ['ramp 16 freq 0.5'] + notes(','.join(['C2 .5, C3 .5, Eb2 .5, C2 .25, G2 .25, Bb2 .5, C2 .5, F2 .5, G2 .5'] * 4), 0.85)), cell='wasp')
example('acid-pif', 'acid', 'PIF', 'PIF', 'a tune with VIBRATO', 120,
        dict(label='', seconds=9.0, score=['play acid pif'] + sets(vibrato=1, tone=0.8) + notes('A3 .5, C4 .5, E4 .5, A4 .5, G4 1, E4 1, F4 .5, E4 .5, D4 .5, C4 .5, E4 2, A3 .5, C4 .5, E4 .5, G4 .5, A4 1, B4 .5, C5 .5, A4 3', 0.9)), cell='pif')
example('acid-laika', 'acid', 'LAIKA', 'LAIKA', 'a sequence, then sample and hold in the filter', 112,
        dict(label='', seconds=5.0, score=['play acid laika'] + sets(freq=0.35, res=0.5, fenv=0.55, adsrd=0.35, adsrs=0.1) + notes(','.join(['F2 .25, F3 .25, C3 .25, F2 .25, Ab2 .5, F2 .25, Eb3 .25'] * 4), 0.8)),
        dict(label='S/H', seconds=6.0, score=['play acid laika'] + sets(freq=0.45, res=0.7, fmod=0.6, fmodsrc=0, lfofreq=0.75, shlag=0.1, fenv=0.1, adsrs=0.9, glide=0.2, v2fine=0.53) + notes('F1 4, Ab1 3, Eb1 3.5', 1.0)), cell='laika')
CHANT = 'D3~ 1.5, F3~ .5, E3~ 1, D3 1, C3~ 1, D3 3'
example('acid-lama', 'acid', 'ACID LAMA', 'ACID LAMA', 'the monk', 90,
        dict(label='MOUNTAIN MORNING', seconds=6.0, score=['play acid lama', 'preset MOUNTAIN MORNING', 'set octave 1'] + notes(CHANT)),
        dict(label='VOWEL ROBOT', seconds=5.5, score=['play acid lama', 'preset VOWEL ROBOT'] + notes('D3 .5, D3 .5, F3 .5, D3 .5, A3 .5, G3 .5, F3 .5, E3 .5, D3 3')), cell='lama')
example('acid-lama-singers', 'acid', 'ACID LAMA', 'THE SINGERS', 'soprano, tenor, growler, screamer', 100,
        dict(label='LA LA LAND', seconds=4.4, score=['play acid lama', 'preset LA LA LAND'] + notes('E4 .5, G4 .5, A4 1, B4 .5, A4 .5, G4 .5, E4 2.5')),
        dict(label='TENOR ON THE FLOOR', seconds=3.6, score=['play acid lama', 'preset TENOR ON THE FLOOR'] + notes('A3 1, C4 .5, D4 .5, E4 3')),
        dict(label='BASEMENT GROWL', seconds=3.0, score=['play acid lama', 'preset BASEMENT GROWL'] + notes('E2 .5, E2 .5, G2 .5, E2 2.5')),
        dict(label='BURNING SCREAM', seconds=2.8, score=['play acid lama', 'preset BURNING SCREAM'] + notes('E3 1, G3 2.5')), cell='lama')
example('acid-vcs3', 'acid', 'VCS3', 'VCS3', 'in circles, tin bells, a UFO', 138,
        dict(label='RUNNING IN CIRCLES', seconds=5.2, score=['play acid vcs3', 'preset RUNNING IN CIRCLES'] + notes(','.join(['E3 .25, G3 .25, A3 .25, G3 .25, D4 .25, C4 .25, D4 .25, E4 .25'] * 6))),
        dict(label='TIN BELLS', seconds=5.5, score=['play acid vcs3', 'preset TIN BELLS'] + notes('E4 1, B3 1, G4 1.5, D4 1, A3 1, E3 4')),
        dict(label='UFO PARKING', seconds=5.5, score=['play acid vcs3', 'preset UFO PARKING', 'ramp 0 stickx .5', 'ramp 3 stickx .7', 'ramp 6 stickx .25', 'ramp 9 stickx .8', 'ramp 12 stickx .5'] + notes('- 1')), cell='vcs3')

example('acid-mangler', 'acid', 'MANGLER', 'MANGLER', 'a tune of 42, an acid line, stairs', 125,
        dict(label='42 MELODY', seconds=5.0, score=['play acid mangler', 'preset 42 MELODY'] + notes('- 1')),
        dict(label='ACID SAW', seconds=5.5, score=['play acid mangler', 'preset ACID SAW', 'ramp 0 cutoff .2', 'ramp 8 cutoff .62'] + notes(','.join(['E2 .25, E2 .25, E3 .25, G2 .25, E2 .25, D3 .25, E2 .25, B2 .25'] * 5))),
        dict(label='LONG STAIRS', seconds=5.5, score=['play acid mangler', 'preset LONG STAIRS', 'ramp 0 cutoff .5'] + notes('- 1')), cell='mangler')
example('acid-avr', 'acid', 'AVR', 'AVR', 'a chip\'s organ, its acid box, its drums, its strings', 124,
        dict(label='UNO ORGAN', seconds=5.0, lead=1.0, score=['play acid avr', 'preset UNO ORGAN'] + notes('A3+C4+E4 1.5, G3+B3+D4 1, F3+A3+C4 1.5, E3+G3+B3 1, A3+C4+E4 3')),
        dict(label='ACID BOX', seconds=5.5, lead=1.0, score=['play acid avr', 'preset ACID BOX', 'ramp 0 a0 .12', 'ramp 8 a0 .5'] + notes(','.join(['A1 .25, A1 .25, A2 .25, C2 .25, A1 .25, G2 .25, A1 .25, E2 .25'] * 5))),
        dict(label='FOUR BIT BREAK', seconds=5.0, lead=1.0, score=['play acid avr', 'preset FOUR BIT BREAK'] + notes('- 1')),
        dict(label='STRINGS OF RAM', seconds=5.0, lead=1.0, score=['play acid avr', 'preset STRINGS OF RAM'] + notes('E3 .5, B3 .5, E4 .5, G4 .5, D3 .5, A3 .5, D4 .5, F#4 .5, E3 .5, B3 .5, G4 3')), cell='avr')

# ---- POLY ---------------------------------------------------------------------------------------------------------------

example('poly-korgm1', 'poly', 'M1', 'M1', 'Piano, Organ 2, Universe', 122,
        dict(label='01 PIANO', seconds=4.2, lead=BOOT, score=['play cell korgm1', 'set program 1'] + notes('A3+C4+E4 .75, A3+C4+E4 .75, G3+B3+D4 .5, - .5, G3+B3+D4 .5, F3+A3+C4 .75, F3+A3+C4 .75, G3+B3+E4 .5, - .5, G3+B3+D4 1.5', 0.7)),
        dict(label='17 ORGAN 2', seconds=4.2, lead=BOOT, score=['play cell korgm1', 'set program 17'] + notes(','.join(['A2 .5, A2 .25, C3 .25, - .25, D3 .25, E3 .5, G3 .25, E3 .25, - .25, D3 .25, C3 .5, G2 .5'] * 2), 0.7)),
        dict(label='00 UNIVERSE', seconds=6.0, lead=BOOT, score=['play cell korgm1', 'set program 0'] + notes('A2+E3+A3+C4 5, F2+C3+A3+E4 5', 1.0)), cell='korgm1')
example('poly-virusc', 'poly', 'VIRUS C', 'VIRUS C', 'a bass, a pad and a lead', 128,
        dict(label='CLUBBASS', seconds=3.8, lead=BOOT, score=['play cell virusc', 'set program 9'] + notes(','.join(['F1 .5, F1 .25, F2 .25, - .25, F1 .25, Ab1 .5, C2 .25, F1 .25, Eb2 .5, C2 .5'] * 2), 0.8)),
        dict(label='Q-PAD', seconds=5.5, lead=BOOT, score=['play cell virusc', 'set program 89'] + notes('F2+C3+Ab3+Eb4 5, Db2+Ab2+F3+C4 5', 1.0)),
        dict(label='SAWZ 2', seconds=4.7, lead=BOOT, score=['play cell virusc', 'set program 99'] + notes('C4 .75, Eb4 .75, F4 1, Ab4 .5, G4 .5, Eb4 .5, F4 4')), cell='virusc')
V = 'POLY/VALVE/presets.lua'
example('poly-valve', 'poly', 'VALVE', 'VALVE', 'Triode Acid, Glass Lead, Old Tubes', 116,
        dict(label='TRIODE ACID', seconds=4.2, score=['play cell valve'] + lua(V, 'TRIODE ACID') + notes(','.join(['E2 .25, E2 .25, E3~ .25, D3 .25, E2 .25, G2~ .25, E2 .25, B2 .25'] * 4), 0.8)),
        dict(label='GLASS LEAD', seconds=5.0, score=['play cell valve'] + lua(V, 'GLASS LEAD') + notes('E4~ 1, G4~ .5, B4~ 1, A4~ .5, F#4~ .5, G4~ .5, E4 4')),
        dict(label='OLD TUBES', seconds=5.2, score=['play cell valve'] + lua(V, 'OLD TUBES') + notes('E3+B3 4, D3+A3 2, C3+G3 3.5', 1.0)), cell='valve')
P = 'POLY/PRO600/presets.lua'
example('poly-pro600', 'poly', 'PRO-600', 'PRO-600', 'Six Hundred, String Machine, Sync Lead', 104,
        dict(label='SIX HUNDRED', seconds=5.2, score=['play cell pro600'] + lua(P, 'SIX HUNDRED') + notes('D3+A3+D4+F#4 1.5, D3+A3+D4+G4 .5, D3+A3+D4+F#4 1, C3+G3+C4+E4 1.5, G2+G3+B3+D4 3.5', 0.92)),
        dict(label='STRING MACHINE', seconds=5.5, score=['play cell pro600'] + lua(P, 'STRING MACHINE') + notes('B2+F#3+B3+D4 4, G2+D3+B3+D4 4', 1.0)),
        dict(label='SYNC LEAD', seconds=4.3, score=['play cell pro600'] + lua(P, 'SYNC LEAD') + notes('B3 .75, D4 .75, F#4 1, E4 .5, D4 .5, B3 3')), cell='pro600')
example('poly-ppg', 'poly', 'PPG WAVE', 'PPG WAVE', 'programs 43, 76, 20', 100,
        dict(label='43', seconds=5.5, lead=BOOT, score=['play cell ppg', 'set program 43'] + notes('A2+E3+C4+G4 4, F2+C3+A3+E4 4', 1.0)),
        dict(label='76', seconds=4.2, lead=BOOT, score=['play cell ppg', 'set program 76'] + notes(','.join(['E2 .5, E3 .25, E2 .25, G2 .5, D3 .25, B2 .25'] * 3), 0.8)),
        dict(label='20', seconds=4.8, lead=BOOT, score=['play cell ppg', 'set program 20'] + notes('E4 .75, G4 .75, B4 1, A4 .5, G4 .5, E4 .5, D4 4')), cell='ppg')
example('poly-dexed', 'poly', 'DEXED', 'DEXED', 'electric piano, brass, steel drum', 100,
        dict(label='E.-PIANO', seconds=5.2, score=['play cell dexed', 'set program 87'] + notes('F2+C3 .03, Ab3 .03, Eb4 .03, G4 1.91, Bb2+F3 .03, Ab3 .03, D4 .03, F4 1.91, Eb2+Bb3 .03, G3 .03, D4 .03, Bb4 3.4', 1.2, 85)),
        dict(label='BRASS', seconds=3.8, score=['play cell dexed', 'set program 135'] + notes('F3+Bb3+D4 .5, - .25, F3+Bb3+D4 .5, - .25, G3+C4+Eb4 .5, - .5, F3+Bb3+D4 2.5', 0.85)),
        dict(label='STEEL DRUM', seconds=4.4, score=['play cell dexed', 'set program 108'] + notes('Bb4 .5, D5 .25, F5 .5, D5 .25, G5 .5, F5 .5, D5 .25, Bb4 .25, C5 .5, F5 .5, Bb4 2', 1.0)), cell='dexed')
example('poly-jd990', 'poly', 'JD-990', 'JD-990', 'Fantasia 990, Slow Sync Lead, Killer Pad', 96,
        dict(label='I08 FANTASIA 990', seconds=5.6, lead=BOOT, score=['play cell jd990', 'set program 7'] + notes('C4+G4 .5, E4 .5, B4 1, D5 .5, G4 .5, E4+A4+C5 4', 1.1)),
        dict(label='I07 SLOW SYNC LEAD', seconds=4.2, lead=BOOT, score=['play cell jd990', 'set program 6'] + notes('A3 1, C4 .5, E4 1, D4 .5, A3 3')),
        dict(label='A01 KILLER PAD', seconds=6.0, lead=BOOT, score=['play cell jd990', 'set program 64'] + notes('A2+E3+C4+G4 4, F2+C3+A3+E4 4', 1.0)), cell='jd990')

# ---- DRUMS: the machines and the models -----------------------------------------------------------------------------------

example('drums-tr707', 'drums', 'TR-707', 'TR-707', 'a house beat with its cowbell and toms', 122,
        dict(label='', seconds=8.6, score=['play cell tr707'] + beats({36: 'X...X...X...X...', 38: '....x.......x...', 39: '....X.......X..o', 42: 'x.o.x.o.x.o.x.o.', 46: '..X...X...X...X.', 56: '................x..x..x.....x.x.', 41: '.............................x.x', 45: '...........................x.x..'}, 4) + ['note 0 0.2 49 90', 'note 16 0.3 49 110', 'note 16 0.2 36 120']), cell='tr707')
example('drums-hr16b', 'drums', 'HR-16:B', 'HR-16:B', 'an electro beat', 108,
        dict(label='', seconds=9.6, lead=BOOT, score=['play cell hr16b'] + beats({35: 'X..x......X..x..', 38: '....X.......X...', 42: 'xoxoxoxoxoxoxo..', 46: '..............x.', 39: '............x...', 48: '................................................X.X.............', 45: '..................................................  ..X.X.......'.replace(' ', ''), 65: '...x..x.....x...', 67: '......x......x..'}, 4) + ['note 16 1 49 110', 'note 16 0.2 35 120']), cell='hr16b')
example('drums-r100', 'drums', 'R-100', 'R-100', 'a latin groove', 112,
        dict(label='', seconds=9.4, lead=BOOT, score=['play cell r100'] + beats({36: 'X.....x.X.....x.', 40: '....X.......X...', 44: 'x.xox.xox.xox.xo', 55: '...x..x....x..xx', 84: 'x..x..x...x.x...', 60: 'oooooooooooooooo', 68: '..............................xx', 51: '................'}, 4) + ['note 16 1 49 110', 'note 16 0.2 36 120']), cell='r100')
example('drums-ry30', 'drums', 'RY30', 'RY30', 'a slow break with congas', 94,
        dict(label='', seconds=11.0, lead=BOOT, score=['play cell ry30'] + beats({36: 'X......x..X.....X......x.xX.....', 38: '....X..o.o..X...', 42: 'x.x.x.x.x.x.x.x.', 46: '..............x.', 63: '..x...x....x..x.', 64: '...x....x....x..', 82: 'xoxoxoxoxoxoxoxo'}, 4, 0.18) + ['note 16 1 49 110', 'note 16 0.2 36 120']), cell='ry30')
example('drums-machina', 'drums', 'MACHINA', 'MACHINA', 'the kit TRX ROOM; the sample rate falls at the end', 126,
        dict(label='', seconds=10.0, score=['play cell machina'] + beats({36: 'X...X...X...X...', 37: '....X.......X..o', 38: '............x...', 40: 'xox.xox.xox.xox.', 41: '..x...x...x...x.', 43: '...x..x....x....', 44: '................................................x..x..x.........', 45: '......................................................  ...x..x...'.replace(' ', '')}, 5)
             + [f'ramp 12 t{t}.srr 0' for t in (1, 2, 5, 6)] + [f'ramp 19 t{t}.srr 100' for t in (1, 2, 5, 6)]), cell='machina')


def machina(name, hits, seconds=6.2):
    """Three bars on one of MACHINA's own kits, as its panel sets it."""
    import sys
    sys.path.insert(0, os.path.join(SRC, '..', 'tools', 'mdref'))
    import kits as shelf
    all_, number = shelf.kits()
    place = {n: i for i, n in enumerate(sorted(number, key=number.get))}   # Models.hpp has them in the order of their numbers
    out = ['play cell machina']
    for t, (drum, knobs, fx, pan) in enumerate(dict(all_)[name], 1):
        out += [f'set t{t}.model {place[drum]}', f'set t{t}.pan {pan}'] + [f'set t{t}.s{k} {v}' for k, v in enumerate(knobs, 1)] + [f'set t{t}.{e} {v}' for e, v in fx.items()]
    return dict(label=name, seconds=seconds, score=out + beats({35 + int(t): line for t, line in hits.items()}, 3) + ['note 12 0.2 36 120'])


example('drums-machina-kits', 'drums', 'MACHINA', 'MACHINA', 'eight of its kits', 122,
        machina('WAREHOUSE', {1: 'X...X...X...X...', 14: '..x...x...x...x.', 3: '....X.......X...', 5: 'x.xxx.xxx.xxx.xx', 6: '..X...X...X...X.', 16: '...........o...x'}),
        machina('ACID HOUSE', {1: 'X...X...X...X...', 2: '....x.......x..o', 3: '....X.......X...', 5: 'xox.xox.xox.xox.', 6: '..X...X...X...X.', 8: '...x..x....x....'}),
        machina('ELECTRO ZAP', {1: 'X.....X...x.....', 2: '....X.......X...', 5: 'x.x.x.x.x.x.x.xx', 6: '......x.......x.', 8: 'x..x..x.x..x..x.', 9: '................................X...', 10: '....................................X...........', 16: '..............x.'}),
        machina('MINIMAL DUST', {1: 'X...X...X...X...', 2: '....x.......x...', 4: '...x......x.....', 5: 'x.oxx.oxx.oxx.ox', 6: '..x...x...x...x.', 12: '......x..x......', 13: 'xxxxxxxxxxxxxxxx', 9: '..............x.'}),
        machina('GLASS BELLS', {1: 'X.......X.x.....', 2: '....x.......x...', 5: 'x.x.x.x.x.x.x.x.', 8: 'x.....x.........', 9: '..x.......x.....', 10: '....x.......x...', 11: '......o..x....x.', 7: 'o...............'}),
        machina('RUST', {1: 'X..X....X.X.....', 2: '....X.......X...', 5: 'x.xxx.xxx.xxx.xx', 6: '..............x.', 8: '...x.....x......', 12: '.......x.....x..', 16: '..........x.....'}),
        machina('TIN TOYS', {1: 'X...X...X...X...', 2: '....X.......X...', 5: 'x.x.x.x.x.x.x.x.', 6: '..x...x...x...x.', 9: 'x..x............', 10: '......x..x......', 11: '............x.x.', 8: '................................x...x...'}),
        machina('HAND DRUMS', {1: 'X......xX.......', 9: '...x..x.....x...', 10: '..x.......xx..x.', 11: '.....x.......x..', 5: 'xoxoxoxoxoxoxoxo', 8: 'x...x...x...x...', 12: 'x..x..x...x.x...', 2: '..............x.'}), cell='machina')


def kit(voices, hits, bars, tempo, seconds, label):
    return dict(label=label, seconds=seconds, score=['play drums -'] + [f'voice {i} {v}' for i, v in enumerate(voices)] + beats(hits, bars) + ['note %g 0.2 0 120' % (4 * bars)])


FOUR = {0: 'X...X...X...X...', 1: '....X.......X...', 2: 'x.x.x.x.x.x.x.x.', 3: '..x...x...x...x.', 4: '...x..x.....x.x.', 5: '..........x..x..'}
BREAK = {0: 'X.....x...X.....', 1: '....X..o.o..X...', 2: 'x.x.x.x.x.x.x.x.', 3: '..............x.', 4: '...........x.x..', 5: '................'}
example('drums-attack', 'drums', 'ATTACK', 'ATTACK', 'electronic drums out of oscillators', 124,
        kit(['BASIC/KICK', 'BASIC/CLAP', 'BASIC/CLOSED HAT', 'BASIC/OPEN HAT', 'BASIC/ZAP', 'BASIC/FM PERC'], FOUR, 3, 124, 6.6, ''))
example('drums-blast', 'drums', 'The others', 'BLAST', 'two operators of FM', 130,
        kit(['BLAST KICK', 'BLAST SNARE', 'BLAST CLOSED HAT', 'BLAST OPEN HAT', 'BLAST WOBBLE TOM', 'BLAST ZAP KICK'], FOUR, 3, 130, 6.4, ''))
example('drums-geonkick', 'drums', 'The others', 'GEONKICK', 'kicks and bells', 126,
        kit(['UNFA TUTORIAL/PSY KICK', 'TIME KIT/SNARE', 'TIME KIT/HIT HAT CLOSED', 'TIME KIT/HIT HAT OPEN', 'GEONKICK BELLS/BELL 3', 'DSOS/SQUILCHY'], {**FOUR, 4: '......o...................o.....', 5: '..........x..x..'}, 3, 126, 6.8, ''))
example('drums-weird', 'drums', 'The others', 'WEIRD', 'a beat of one oscillator and noise', 124,
        dict(label='', seconds=6.4, score=['play drums -', 'voice 0 #3', 'voice 1 #3', 'voice 2 #3', 'voice 3 #3',
                                                           'set 0.wd.osc.freq 0.45', 'set 0.wd.osc.decay 0.3', 'set 0.wd.pitch.amount 0.6', 'set 0.wd.mix 0.1', 'set 0.wd.osc.wave 1',
                                                           'set 1.wd.osc.freq 0.34', 'set 1.wd.osc.decay 0.35', 'set 1.wd.mix 0.75', 'set 1.wd.noise.decay 0.5',
                                                           'set 2.wd.mix 1', 'set 2.wd.noise.type 1', 'set 2.wd.noise.cutoff 0.95', 'set 2.wd.noise.decay 0.25'] + beats({3: 'X...X...X...X...', 0: '..x...x.x..x..x.', 1: '....X.......X...', 2: 'x.x.x.xxx.x.x.x.'}, 3)))
example('drums-bell', 'drums', 'The others', 'BELL', 'the cowbell and what became of it', 116,
        dict(label='', seconds=6.8, score=['play drums -', 'voice 0 TUNED/808 BELL LOW', 'voice 1 TUNED/808 BELL HIGH', 'voice 2 TUNED/AGOGO TICK', 'voice 3 TUNED/COWBASS', 'voice 4 NIJIMON BELL/TACO DRIFT'] + beats({0: 'x..x..x...x.x...', 1: '......x..x......', 2: 'o.o.o.o.o.o.o.o.', 3: 'X.......X.....x.', 4: '................................x...............'}, 3)))
example('drums-mesh', 'drums', 'The others', 'MESH', 'marimba, tom, steel tongue, a singing bowl', 104,
        dict(label='', seconds=9.0, score=['play drums -', 'voice 0 PHYSICAL/FLOOR TOM', 'voice 1 PHYSICAL/MARIMBA', 'voice 2 PHYSICAL/STEEL TONGUE', 'voice 3 PHYSICAL/WOOD BLOCK', 'voice 4 PHYSICAL/SINGING BOWL'] + beats({0: 'X.....x.x.......', 1: 'x..x..x..x..x.x.', 2: '....x.....x.....', 3: '..o...o...o...o.', 4: 'X...............'}, 3) + ['note 12 1 4 120']))
example('drums-acoustic', 'drums', 'The others', 'ACOUSTIC', 'a real kit, rebuilt', 100,
        kit(['REAL KIT/KICK', 'REAL KIT/SNARE', 'REAL KIT/CLOSED HAT', 'REAL KIT/OPEN HAT', 'REAL KIT/FLOOR TOM', 'REAL KIT/CRASH'], BREAK, 3, 100, 9.0, ''))
EXAMPLES[-1]['parts'][0]['score'].append('note 12 1 5 115')

# ---- DRONE --------------------------------------------------------------------------------------------------------------

example('drone-drone', 'drone', 'DRONE', 'DRONE', 'grains of a table, then as a wavetable', 90,
        dict(label='GRAIN', seconds=9.0, lead=1.0, score=['play drone -'] + sets(TABLE=3, CHORD=2, VOICES=4, NOTE=0.42, SCAN=0.6, SIZE=0.6, PITCH_SPREAD=0.3, QUANTIZE=3, SCATTER=0.3, STEREO=0.9, ATTACK=0.3) + ['ramp 6 DENSITY 0.55', 'ramp 13 DENSITY 0.25']),
        dict(label='WAVETABLE', seconds=7.0, lead=1.0, score=['play drone -'] + sets(MODE=1, TABLE=4, CHORD=6, VOICES=4, NOTE=0.3, SCAN=0.58, MOVE=1, DETUNE=0.35, STEREO=0.9, ATTACK=0.3)))
example('drone-swarm', 'drone', 'The SWARM', 'SWARM', 'eight oscillators drift apart and come back', 90,
        dict(label='', seconds=13.0, lead=0.5, score=['play swarm -'] + sets(q=0.3, ffloor=0.2, fsw=0.42, env=0.6, drive=0.15, pitch=0.3, swarm=0.5) + ['at 0 press 1', 'ramp 3 swarm 0.5', 'ramp 8 swarm 0.95', 'ramp 14 swarm 0.5', 'ramp 9 pitch 0.3', 'ramp 14 pitch 0.42', 'at 17 press 0']))
example('drone-partials', 'drone', 'PARTIALS', 'PARTIALS', 'a chord out of sines, STRETCH turning it to bells', 80,
        dict(label='', seconds=13.0, score=['play partials -'] + sets(partials=0.6, a=0.45, r=0.7, shimmer=0.5, spread=0.9) + ['ramp 8 stretch 0.5', 'ramp 13 stretch 0.62', 'ramp 3 tilt 0.5', 'ramp 8 tilt 0.35'] + notes('A2+E3+B3 7.5, F2+C3+A3 7', 1.0)))

# ---- 99 EURO ------------------------------------------------------------------------------------------------------------

example('rack99-acid', 'rack99', 'Patches', 'ACID BOX', 'a saw, a filter, an envelope and their cables', 124,
        dict(label='', seconds=8.4, score=['play cell modular'] + patch('ACID BOX') + notes(','.join(['D2 .25, D2 .25, D3 .25, F2 .25, D2 .25, C3! .25, D2 .25, A2 .25'] * 8), 0.8) + ['ramp 16 vf1.cutoff 0.45']), cell='modular')
example('rack99-string', 'rack99', 'Patches', 'STRING IN A HALL', 'noise in a bucket brigade, and a reverb', 92,
        dict(label='', seconds=10.0, score=['play cell modular'] + patch('STRING IN A HALL') + notes('D3 .5, A3 .5, D4 .5, F4 .5, E4 1, C4 1, A3 .5, G3 .5, A3 .5, F3 .5, D3 4', 0.5)), cell='modular')
example('rack99-bug', 'rack99', 'Patches', 'A BUG IN THE ROOM', 'a woggle bug wanders about, nobody plays', 120,
        dict(label='', seconds=9.0, lead=2.0, score=['play cell modular'] + patch('A BUG IN THE ROOM')), cell='modular')

# ---- CHIP ---------------------------------------------------------------------------------------------------------------

ARP = ','.join(['A3 .25, C4 .25, E4 .25, A4 .25'] * 2 + ['F3 .25, A3 .25, C4 .25, F4 .25', 'G3 .25, B3 .25, D4 .25, G4 .25'])
TUNE = 'A4 .5, C5 .25, E5 .5, D5 .25, C5 .5, B4 .5, G4 .25, A4 1.6'


def chip(n, name, heading, title, *parts, tempo=125):
    example('chip-' + name, 'chip', heading, title, ', '.join(p[0].title() for p in parts), tempo,
            *[dict(label=p[0], seconds=p[2], score=[f'play chip {n}', f'preset {p[0]}'] + notes(p[1], *p[3:])) for p in parts])


CHORDS = 'A2+E3+A3+C4 2, F2+C3+A3+C4 2'
chip(1, 'opl3', 'The chips', 'OPL3', ('BRASS', 'A3+C4+E4 .5, - .25, A3+C4+E4 .75, G3+B3+D4 .5, F3+A3+C4 2', 2.6), ('BELL', TUNE, 3.2, 1.2))
chip(3, 'opm', 'The chips', 'OPM', ('E.PIANO', 'A2+E3+G3+C4 2, D3+F3+A3+C4 2', 2.8, 1.0), ('BASS', ','.join(['A1 .5, A2 .25, A1 .25, G1 .5, C2 .5'] * 2), 2.2))
chip(4, 'opn2', 'The chips', 'OPN2', ('BASS', ','.join(['E1 .25, E2 .25, E1 .25, G1 .25, E1 .25, D2 .25, B1 .5'] * 2), 2.2), ('BRASS', 'E4 .5, G4 .5, B4 .75, A4 .25, E4 2', 2.8))
chip(5, 'opz', 'The chips', 'OPZ', ('BELL', TUNE, 3.0, 1.2), ('ORGAN', CHORDS, 2.4))
chip(7, 'sid6581', 'The chips', 'SID 6581', ('PWM LEAD', TUNE, 2.6), ('ARP CHORD', 'A2 1, F2 1, G2 1, A2 1', 2.4), ('ACID BASS', ','.join(['A1 .25, A2 .25, A1 .25, C2 .25, A1 .25, G2 .25, E2 .25, A1 .25'] * 2), 2.4))
chip(9, 'ay', 'The chips', 'AY-3-8910', ('BUZZ BASS', 'A1 .5, A1 .25, A2 .25, G1 .5, C2 .5, A1 1', 2.0), ('ARP LEAD', 'A3 1, C4 1, F3 1, G3 1', 2.4))
chip(10, 'sn76489', 'The chips', 'SN76489', ('PLUCK', ARP, 2.6))
chip(11, 'nes', 'The chips', 'NES 2A03', ('THIN LEAD', TUNE, 2.6), ('TRI BASS', 'A2 .5, A2 .25, A3 .25, G2 .5, C3 .5, A2 1', 2.0))
chip(12, 'gameboy', 'The chips', 'GAME BOY', ('PULSE+WAVE', ARP, 2.4), ('WAVE BASS', 'A2 .5, A2 .25, A3 .25, G2 .5, C3 .5, A2 1', 2.0))
chip(13, 'pokey', 'The chips', 'POKEY', ('PURE 16 BIT', TUNE, 2.6), ('GRIT 8 BIT', 'A2 .5, C3 .5, E3 .5, A3 1', 1.8))
chip(14, 'scc', 'The chips', 'SCC', ('ORGAN', ARP, 2.4), ('BRASS', TUNE, 2.8))
chip(15, 'cz', 'The chips', 'CZ', ("STRINGS 1+1'", 'A2+E3+A3+C4 3, F2+C3+A3+C4 3', 3.6, 1.0), ('RESO BASS', ','.join(['A1 .25, A1 .25, A2 .25, C2 .25, A1 .25, G2 .25, E2 .5'] * 2), 2.4), ('RING BELL', TUNE, 3.0, 1.2))
chip(16, 'mt65', 'The chips', 'MT-65', ('ELEC ORGAN', CHORDS, 2.2), ('MANDOLIN', TUNE, 2.6), ('VIBRAPHONE', 'A3+C4+E4+G4 2', 2.0, 1.2))
example('chip-esq1', 'chip', 'The chips', 'ESQ-1', 'a program of its own', 110,
        dict(label='', seconds=8.0, lead=BOOT, score=['play chip 17'] + notes('A2+E3+A3+C4 3, F2+C3+A3+C4 3, G2+D3+G3+B3 1, A2+E3+A3+C4 6', 0.97)))
chip(18, 'sp0256', 'The chips', 'SP0256-AL2', ('WORD PER KEY', 'C3 2, E3 2, G3 2, A3 2', 4.2))
