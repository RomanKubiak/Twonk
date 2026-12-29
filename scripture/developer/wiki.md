# Documentation, and making the wiki

| Written where | For |
|---|---|
| [scripture/manual/](../manual/README.md) | who plays Twonk |
| `scripture/developer/`, these pages | who changes it for the first time |
| the rest of [scripture/](../README.md) | how each part works |
| comments in the code | what a class or function is for |

A change to what can be seen or done changes the manual in the same commit, pictures included.

## Comments

`///` with `@brief`, on every class and every public function whose name does not say it all: what it is for, which thread may
call it, units and ranges, who owns what is handed over. Not how it works, unless that is surprising. The rules:
[STYLE_STATE.md](../STYLE_STATE.md). `doxygen` in the repository's root makes `scripture/api/html`, and `scripture/api/warnings.log` lists
broken references.

## Pictures

[shots.txt](../tools/shots.txt) has a line for each: its name, its caption, which code it shows, how it is made.

    brain/build.sh host
    scripture/tools/shots.sh                  # all of them, some minutes
    scripture/tools/shots.sh mix fx-riot      # these two

They land in `scripture/manual/images/`. In a page: `![The mixer](images/mix.png)`. The third field is where else the wiki shows it: a picture
with `brain/src/MIXER` is on that folder's page of the source reference, one with `brain/src/MIXER/RIOT` also under RIOT's title.

## Sounds

The pictures with a triangle in the manual and on the cells' pages lead to sound examples. They are played, not recorded:
[scores.py](../../brain/tools/sounds/scores.py) has a short score for each, [render.cpp](../../brain/tools/sounds/render.cpp) plays it through
the instrument's own code faster than real time, and [sounds.py](../../brain/tools/sounds/sounds.py) evens the loudness, draws the picture and
writes the links into the pages.

    brain/build.sh host
    (cd brain/test && make JOBS=8 render_sounds)
    brain/tools/sounds/sounds.py                       # all of them, under a minute
    brain/tools/sounds/sounds.py fx-riot acid-303      # these two
    brain/test/render_sounds --values cell riot        # what a score can set (with TWONK_CELLS=brain/build/host/cells)

They land in `scripture/manual/sounds/`: `NAME.webm`, Opus with the picture as its video track, and `NAME.avif`, the picture. A new effect or
synth gets an entry in `scores.py`; an effect is heard dry first, then with it. Only phrases go in, never a single raw sound of a machine
whose ROM belongs to somebody. A machine whose ROM is missing keeps the example it had. Listen to what you changed: the script only
finds silence.

GitHub shows the pictures in a wiki but plays no sound there: it removes `<audio>`, and blocks media that come from a repository. So in the
wiki a picture leads to a page with players, https://romankubiak.github.io/Twonk/, which GitHub Pages serves from the branch `gh-pages`
(`PLAYER` in [wiki.py](../tools/wiki.py); empty, the pictures lead to the files, as downloads). After a change to the sounds, put it there again:

    git clone --branch gh-pages --single-branch git@github.com:RomanKubiak/Twonk.git ../Twonk.pages
    brain/tools/sounds/sounds.py --page ../Twonk.pages
    cd ../Twonk.pages && git add -A && git commit -m "from the repository" && git push

## The wiki

    scripture/tools/wiki.py --check           # -> build/wiki

It needs Python 3 and Doxygen and makes GitHub's kind of wiki, flat pages with a sidebar: the manual, this guide, every other `.md`,
and the source reference, one page for each folder of the code with its pictures. Links between the files become links between the
pages, links to code lead to the repository. `--check` fails if one leads nowhere.

The pages are made anew each time, so nothing is edited in the wiki itself.

### Onto GitHub

The wiki is a repository of its own. GitHub makes it when the first page is saved by hand: Settings > General > Features > Wikis on, then
the Wiki tab, "Create the first page". Then:

    git clone git@github.com:RomanKubiak/Twonk.wiki.git ../Twonk.wiki
    scripture/tools/wiki.py --check --out ../Twonk.wiki
    cd ../Twonk.wiki && git add -A && git commit -m "from the repository" && git push

`--out` empties the folder first, except for its `.git`, and refuses one that holds something other than a wiki. For that, the
page made by hand has to go before the first run.

The first page of the wiki lists every page. Its tables of cells are made from the manual: an insert's **Kind** is the row it has in
the table at the top of [inserts.md](../manual/inserts.md), and **What it is** is the first sentence under its heading there, in
[acid.md](../manual/acid.md) or in [poly.md](../manual/poly.md). A cell with no heading in these gets the first sentence of its own
page in `scripture/brain/cells/`. So begin both with a sentence that says what the thing is.
