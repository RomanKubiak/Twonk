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
