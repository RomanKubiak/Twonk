#!/usr/bin/env python3
"""Makes the sound examples of the manual: plays the scores of scores.py through the instruments themselves (render.cpp,
faster than real time), and leaves for each a sound and a picture of it in scripture/manual/sounds.

    (cd brain/test && make JOBS=8 render_sounds)     the player; the cells come from ./build.sh host
    brain/tools/sounds/sounds.py [--jobs 8] [--keep DIR] [name ...]
    brain/tools/sounds/sounds.py --page DIR          no playing: a web page with all of them and their players

NAME.webm is Opus, with the picture as its video track, so it plays in <audio> and in <video>; NAME.avif is the picture.
Then it writes the links under the manual's pictures (and at the head of the cells' pages) where they are not yet.
Needs numpy, scipy, Pillow and ffmpeg. The machines with ROMs play only where their ROMs are; the chips' are looked for in
TWONK_ROMS (food/roms).
"""
import argparse, html, os, re, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.signal import resample_poly

HERE = os.path.dirname(os.path.realpath(__file__))
sys.path.insert(0, HERE)
import scores  # noqa: E402

BRAIN = os.path.realpath(os.path.join(HERE, '..', '..'))
DOCS = os.path.join(BRAIN, '..', 'scripture')
OUT = os.path.join(DOCS, 'manual', 'sounds')
RATE = 48000
LOUD, PEAK = -18.0, -1.5   # LUFS, dBFS
GAP = 0.25                 # seconds between the parts


def play(lines, tempo, seconds, lead, tmp, name, into=None):
    """The score played: samples x 2."""
    out = os.path.join(tmp, name + '.f32')
    head = [lines[0], f'out {out}', f'tempo {tempo}', f'seconds {seconds}', f'lead {lead}']
    if into is not None:
        into.astype(np.float32).tofile(out + '.in')
        head.append(f'in {out}.in')
    run = subprocess.run([os.path.join(BRAIN, 'test', 'render_sounds')], input='\n'.join(head + lines[1:]) + '\n', text=True, capture_output=True, cwd=os.path.join(BRAIN, 'test'),
                         env={**os.environ, 'TWONK_CELLS': os.path.join(BRAIN, 'build/host/cells'),
                              'TWONK_ROMS': os.environ.get('TWONK_ROMS', os.path.join(BRAIN, '../food/roms')), 'TWONK_DATA': tmp}, timeout=600)
    if run.returncode:
        raise RuntimeError(f'{name}: {run.stderr.strip()[-400:]}')
    return np.fromfile(out, np.float32).reshape(-1, 2)[:int(seconds * RATE)].astype(float)


def loudness(x):
    """LUFS after BS.1770: K-weighted, 400 ms blocks, gated."""
    from scipy.signal import lfilter
    y = lfilter([1.53512485958697, -2.69169618940638, 1.19839281085285], [1, -1.69065929318241, 0.73248077421585], x, axis=0)
    y = lfilter([1, -2, 1], [1, -1.99004745483398, 0.99007225036621], y, axis=0)
    p = np.array([np.sum(np.mean(y[i:i + 19200] ** 2, axis=0)) for i in range(0, max(1, len(y) - 19199), 4800)]) + 1e-12
    p = p[-0.691 + 10 * np.log10(p) > -70]
    if not len(p):
        return -120.0
    p = p[p > p.mean() * 0.1]
    return -0.691 + 10 * np.log10(p.mean())


def even(x, to=LOUD):
    """As loud as the others, and its peaks held under the ceiling by turning it down, not by limiting."""
    lufs, peak = loudness(x), 20 * np.log10(np.abs(resample_poly(x, 4, 1, axis=0)).max() + 1e-12)
    gain = min(to - lufs, PEAK - peak)
    return x * 10 ** (gain / 20), lufs, peak, gain


def trim(x):
    """Without what is too quiet to hear at its end, 55 dB down."""
    loud = np.flatnonzero(np.abs(x).max(axis=1) > np.abs(x).max() * 10 ** (-55 / 20))
    return x[:loud[-1] + int(0.3 * RATE)]


def fade(x, begin=0.002, end=0.25):
    x = x.copy()
    a, b = int(begin * RATE), int(end * RATE)
    x[:a] *= np.linspace(0, 1, a)[:, None]
    x[-b:] *= np.cos(np.linspace(0, np.pi / 2, b))[:, None] ** 2
    return x


# ---- the picture ----------------------------------------------------------------------------------------------------------

W, H, LEFT = 880, 112, 236


def font(size, name='Karla-Regular.ttf'):
    return ImageFont.truetype(os.path.join(BRAIN, 'build/host/fonts', name), size)


def picture(e, x, marks):
    """The name, a triangle to press, and the wave: how high its sound is gives each bar its colour."""
    im = Image.new('RGB', (W * 2, H * 2), (11, 8, 24))
    d = ImageDraw.Draw(im)
    pink, cyan, dim, white = (255, 60, 172), (60, 230, 255), (139, 131, 178), (240, 238, 255)
    d.rectangle([2, 2, W * 2 - 3, H * 2 - 3], outline=(58, 46, 104), width=2)
    d.ellipse([22, 72, 102, 152], outline=pink, width=5)
    d.polygon([(52, 92), (52, 132), (84, 112)], fill=pink)
    size = 38
    while d.textlength(e['title'], font(size)) > LEFT * 2 - 140:
        size -= 1
    d.text((122, 66), e['title'], font=font(size), fill=white, anchor='lm')
    line, words, small = '', e['line'].split(), font(21)
    rows = []
    for w in words:
        if d.textlength(line + ' ' + w, small) > LEFT * 2 - 140:
            rows, line = rows + [line], w
        else:
            line = (line + ' ' + w).strip()
    for i, r in enumerate(rows + [line]):
        d.text((122, 104 + 27 * i), r, font=small, fill=dim, anchor='lm')
    bars, step = (W - LEFT - 14) // 4, 8
    mono = x.mean(axis=1)
    edges = np.linspace(0, len(x), bars + 1).astype(int)
    top = np.abs(x).max() + 1e-9
    begins = [m[0] / len(x) * bars for m in marks]
    for i in range(bars):
        piece, both = mono[edges[i]:edges[i + 1]], x[edges[i]:edges[i + 1]]
        level = (np.abs(both).max() / top) ** 0.8
        spec = np.abs(np.fft.rfft(piece * np.hanning(len(piece)))) ** 2 + 1e-15
        centre = np.exp(np.sum(spec * np.log(np.fft.rfftfreq(len(piece), 1 / RATE) + 30)) / np.sum(spec))
        c = np.clip(np.log2(centre / 120) / 5, 0, 1)
        colour = tuple(int(pink[k] + (cyan[k] - pink[k]) * c) for k in range(3))
        if marks and marks[0][1] == 'DRY' and len(begins) > 1 and i < begins[1]:
            colour = tuple(int(v * 0.35 + 50) for v in (120, 115, 150))
        h, at = max(2, level * 80), LEFT * 2 + i * step
        d.rectangle([at, 122 - h, at + 4, 122 + h], fill=colour)
    for (begin, label), b in zip(marks, begins):
        at = LEFT * 2 + int(b) * step
        if begin:
            d.line([at - 3, 16, at - 3, H * 2 - 16], fill=(98, 84, 160), width=2)
        d.text((at + 4, 22), label, font=font(17), fill=dim, anchor='lm')
    return im.resize((W, H), Image.LANCZOS)


# ---- one example ------------------------------------------------------------------------------------------------------------

def make(e, dry, tmp, keep):
    pieces, marks, at, said = [], [], 0, []
    for n, part in enumerate(e['parts']):
        name = f'{e["name"]}-{n}'
        if part.get('dry'):
            loop = dry[part['dry']]
            into = np.vstack([loop] * part.get('rounds', 1))
            x = into if part['score'] is None else play(part['score'], e['tempo'], part['seconds'], part['lead'], tmp, name, into)
        else:
            x = play(part['score'], e['tempo'], part['seconds'], part.get('lead', 0.4), tmp, name)
        if np.abs(x).max() < 1e-3:
            raise RuntimeError(f'{name}: silence')
        x = x if part['score'] is None else trim(x)
        x, lufs, peak, gain = even(x, LOUD if part.get('score') else LOUD - 1)
        said.append(f'{lufs:6.1f} LUFS {peak:5.1f} dB {gain:+5.1f}')
        marks.append((at, part['label']))
        ends = part.get('score') is None
        pieces += [fade(x, end=0.03 if ends else 0.25), np.zeros((int(GAP * RATE), 2))]
        at += len(x) + int(GAP * RATE)
    x = np.vstack(pieces[:-1])
    if keep:
        np.savetxt(os.path.join(keep, e['name'] + '.at'), [m[0] for m in marks])
        x.astype(np.float32).tofile(os.path.join(keep, e['name'] + '.f32'))
    im = picture(e, x, [m for m in marks if m[1]] if any(m[1] for m in marks) else [])
    png, raw = os.path.join(tmp, e['name'] + '.png'), os.path.join(tmp, e['name'] + '.all')
    im.save(png)
    x.astype(np.float32).tofile(raw)
    sound, shown, long = os.path.join(OUT, e['name'] + '.webm'), os.path.join(OUT, e['name'] + '.avif'), len(x) / RATE
    im.save(shown, quality=62, speed=2)
    run = subprocess.run(['ffmpeg', '-y', '-v', 'error', '-loop', '1', '-framerate', '10', '-i', png, '-f', 'lavfi', '-i', f'color=c=white:s=2x{H - 16}:r=10',
                          '-f', 'f32le', '-ar', str(RATE), '-ac', '2', '-i', raw,
                          '-filter_complex', f"[0][1]overlay=x='{LEFT}+{W - LEFT - 14}*t/{long:.3f}':y=8,format=yuv420p[v]", '-map', '[v]', '-map', '2:a', '-t', f'{long:.3f}',
                          '-c:v', 'libvpx-vp9', '-b:v', '0', '-crf', '42', '-g', '600', '-row-mt', '1', '-threads', '2', '-deadline', 'good', '-cpu-used', '3',
                          '-c:a', 'libopus', '-b:a', '88k', '-metadata', f'title=Twonk: {e["title"]}, {e["line"]}', '-map_metadata:s', '-1', '-fflags', '+bitexact', sound], capture_output=True, text=True)
    if run.returncode:
        raise RuntimeError(f'{e["name"]}: {run.stderr[-400:]}')
    return f'{e["name"]:22} {long:5.1f} s {os.path.getsize(sound) // 1000:4} kB, picture {os.path.getsize(shown) // 1000:2} kB   ' + ' | '.join(said)


def link(e, base):
    """What a page shows of it: the picture, which leads to the sound."""
    alt = f'Listen: {e["title"]}, {e["line"]}'
    return f'[![{alt}]({base}/{e["name"]}.avif)]({base}/{e["name"]}.webm)'


def write():
    """The links into the pages, under the pictures of their sections, replacing those there were."""
    pages = {}
    for e in scores.EXAMPLES:
        if not os.path.exists(os.path.join(OUT, e['name'] + '.webm')):
            continue
        pages.setdefault(os.path.join(DOCS, 'manual', e['page'] + '.md'), []).append((e, e['heading'], 'sounds'))
        if e['cell'] and os.path.exists(os.path.join(DOCS, 'brain/cells', e['cell'] + '.md')):
            pages.setdefault(os.path.join(DOCS, 'brain/cells', e['cell'] + '.md'), []).append((e, None, '../../manual/sounds'))
    for path, examples in pages.items():
        kept, was = [], False
        for x in open(path, encoding='utf-8').read().split('\n'):   # without the links of before, and the empty line after each
            mine = x.startswith('[![Listen: ')
            if not mine and not (was and not x):
                kept.append(x)
            was = mine
        under = {}
        for e, heading, base in examples:
            under.setdefault(heading, []).append(link(e, base))
        for heading, links in under.items():
            at = next((i for i, x in enumerate(kept) if (re.match(r'# ', x) if heading is None else re.fullmatch(r'#+ ' + re.escape(heading), x))), None)
            if at is None:
                raise SystemExit(f'{path}: no heading {heading}')
            nxt = next((i for i in range(at + 1, len(kept)) if re.match(r'#+ ', kept[i])), len(kept))
            shown = [i for i in range(at + 1, nxt) if kept[i].startswith('![')] if heading else []
            after = shown[-1] if shown else at
            kept[after + 1:after + 1] = [''] + [y for x in links for y in (x, '')][:-1]
        open(path, 'w', encoding='utf-8').write('\n'.join(kept))


PAGE = """<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>Twonk: listen</title>
<style>
:root{color-scheme:dark}
body{margin:0 auto;max-width:912px;padding:24px 16px 80px;background:#0b0818;color:#f0eeff;font:16px/1.5 system-ui,sans-serif}
h1{margin:0;font-size:28px}h2{margin:40px 0 12px;color:#3ce6ff;font-size:19px}a{color:#ff6cbf}p{color:#b3acd6}
button{display:block;position:relative;width:100%;padding:0;margin:0 0 10px;border:0;background:none;cursor:pointer;scroll-margin:40vh;border-radius:4px}
button img{display:block;width:100%;height:auto}
button:focus-visible,button:target{outline:2px solid #3ce6ff;outline-offset:2px}
i{position:absolute;top:7%;bottom:7%;left:LEFT%;width:2px;background:#fff;display:none}
.on i{display:block}
</style></head><body>
<h1>Twonk: listen</h1>
<p>The instruments and effects, played by the instrument's own code. Press a picture to hear it, again to stop; press in its wave to go there.
An effect is heard without it first, then with it. <a href="https://github.com/RomanKubiak/Twonk/wiki">The manual is in the wiki.</a></p>
BODY
<script>
const LEFT = FROM, WIDE = SPAN, sound = new Audio()
let now = null
function stop() { sound.pause(); if (now) now.classList.remove('on'); now = null }
function play(b, share) {
  if (now !== b) { stop(); now = b; b.classList.add('on'); sound.src = b.id + '.webm' }
  const go = () => { if (share > 0) sound.currentTime = share * sound.duration }
  sound.readyState ? go() : sound.addEventListener('loadedmetadata', go, { once: true })
  sound.play().catch(stop)
}
for (const b of document.querySelectorAll('button')) b.onclick = e => {
  const r = b.getBoundingClientRect(), share = e.detail ? ((e.clientX - r.left) / r.width - LEFT) / WIDE : 0
  now === b && share <= 0 ? stop() : play(b, Math.min(share, 0.99))
}
sound.onended = stop
;(function draw() {
  if (now && sound.duration) now.lastElementChild.style.left = 100 * (LEFT + WIDE * sound.currentTime / sound.duration) + '%'
  requestAnimationFrame(draw)
})()
const asked = document.getElementById(location.hash.slice(1))
if (asked) { asked.scrollIntoView({ block: 'center' }); asked.focus() }
</script></body></html>
"""


def page(folder):
    """A folder to put on the web: index.html, the sounds and their pictures. #NAME is an example's own address."""
    os.makedirs(folder, exist_ok=True)
    names = dict(inserts='Effects', acid='ACID', poly='POLY', drums='Drums', drone='DRONE', rack99='99€', chip='Sound chips')
    body = []
    for which, title in names.items():
        body.append(f'<h2>{title}</h2>')
        for e in scores.EXAMPLES:
            if e['page'] == which and os.path.exists(os.path.join(OUT, e['name'] + '.webm')):
                for kind in ('webm', 'avif'):
                    shutil.copy(os.path.join(OUT, f'{e["name"]}.{kind}'), folder)
                alt = html.escape(f'{e["title"]}, {e["line"]}', quote=True)
                body.append(f'<button id="{e["name"]}"><img src="{e["name"]}.avif" width="{W}" height="{H}" alt="{alt}" loading="lazy"><i></i></button>')
    text = PAGE.replace('left:LEFT%', f'left:{100 * LEFT / W:.2f}%').replace('FROM', f'{LEFT / W:.4f}').replace('SPAN', f'{(W - LEFT - 14) / W:.4f}').replace('BODY', '\n'.join(body))
    open(os.path.join(folder, 'index.html'), 'w', encoding='utf-8').write(text)
    open(os.path.join(folder, '.nojekyll'), 'w').close()


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--jobs', type=int, default=8)
    a.add_argument('--keep')
    a.add_argument('names', nargs='*')
    a.add_argument('--page')
    a = a.parse_args()
    if a.page:
        return page(a.page)
    wanted = [e for e in scores.EXAMPLES if not a.names or e['name'] in a.names]
    os.makedirs(OUT, exist_ok=True)
    if a.keep:
        os.makedirs(a.keep, exist_ok=True)
    bad = 0
    with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(a.jobs) as pool:
        used = {p['dry'] for e in wanted for p in e['parts'] if p.get('dry')}
        used |= {'kit', 'riff'} if 'mix' in used else set()
        jobs = {k: pool.submit(play, scores.DRY[k][2], scores.DRY[k][0], scores.DRY[k][1], 0.4, tmp, 'dry-' + k) for k in used if k != 'mix'}
        dry = {}
        for k, j in jobs.items():
            x = j.result()
            dry[k] = fade(x * 10 ** ((-18 - loudness(x)) / 20), end=0.02)   # as a strip carries it
            dry[k] *= min(1.0, 0.9 / np.abs(dry[k]).max())
        if 'mix' in used:
            dry['mix'] = 0.75 * dry['kit'] + 0.5 * dry['riff']
        for j in [pool.submit(make, e, dry, tmp, a.keep) for e in wanted]:
            try:
                print(j.result(), flush=True)
            except Exception as why:  # noqa: BLE001 - the others go on
                bad += 1
                print('FAILED', why, flush=True)
    write()
    sizes = [os.path.getsize(os.path.join(OUT, f)) for f in os.listdir(OUT)]
    print(f'{len(sizes)} files, {sum(sizes) / 1e6:.1f} MB; {bad} failed')
    return bad > 0


if __name__ == '__main__':
    sys.exit(main())
