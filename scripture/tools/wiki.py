#!/usr/bin/env python3
"""Makes the GitHub wiki of Twonk: the manual, the developer guide, every .md of the repository and the
source reference that Doxygen reads out of the code, as flat Markdown pages with a sidebar.

    scripture/tools/wiki.py [--out build/wiki] [--no-code] [--check]

--out      where the pages go (default build/wiki, made anew each time)
--no-code  without the source reference (no Doxygen)
--check    exit 1 when a link or a picture leads nowhere

It writes files and nothing else: scripture/developer/wiki.md says how they get to GitHub.
"""
import argparse, collections, glob, html, os, re, shutil, subprocess, sys, tempfile
import xml.etree.ElementTree as ET

ROOT = os.path.realpath(os.path.join(os.path.dirname(__file__), '..', '..'))
BLOB = 'https://github.com/RomanKubiak/Twonk/blob/master/'
TREE = 'https://github.com/RomanKubiak/Twonk/tree/master/'
RAW = 'https://github.com/RomanKubiak/Twonk/raw/master/'
# Where a sound example plays: a web page with the players, made by brain/tools/sounds/sounds.py --page, which takes the example's
# name after a #. Empty while there is none: then the link is the sound's file, which GitHub hands out as a download.
PLAYER = 'https://romankubiak.github.io/Twonk/'
SKIP = ('/upstream/', '/third_party/', 'food/', 'eyes/c2/buildroot/', '/.pio/')
LIMIT = 400_000   # GitHub stops rendering somewhat above this many bytes

# The order of the sidebar: section, prefix of its pages' names, the folder (or pattern) of its files.
SECTIONS = [
    ('User manual', 'Manual', r'scripture/manual/([^/]+)\.md'),
    ('Developer guide', 'Developer', r'scripture/developer/([^/]+)\.md'),
    ('Cells', 'Cell', r'scripture/brain/cells/([^/]+)\.md'),
    ('Brain', 'Brain', r'scripture/brain/(?:mixer/|samples/|tools/)?([^/]+)\.md'),
    ('Limbs', 'Limb', r'scripture/limbs/(?:[^/]+/)?([^/]+)\.md'),
    ('Eyes', 'Eyes', r'scripture/eyes/([^/]+)\.md'),
    ('Body', 'Body', r'scripture/body/(?:[^/]+/)?([^/]+)\.md'),
    ('Project', 'Project', r'scripture/([^/]+)\.md'),
    ('Notes beside the code', 'Note', r'(.+)\.md'),
]

problems = []


def git_files():
    out = subprocess.run(['git', '-C', ROOT, 'ls-files', '--cached', '--others', '--exclude-standard'], capture_output=True, text=True, check=True).stdout
    return [f for f in out.split('\n') if f and not any(s in '/' + f if s[0] == '/' else f.startswith(s) for s in SKIP) and os.path.exists(os.path.join(ROOT, f))]


def read(path):
    with open(os.path.join(ROOT, path), encoding='utf-8') as f:
        return f.read()


def slug(text):
    return re.sub(r'-+', '-', re.sub(r'[^\w€+.-]+', '-', text)).strip('-')


def title_of(text, path):
    m = re.search(r'^#\s+(.+?)\s*#*$', text, re.M)
    return re.sub(r'[`*]|\[([^\]]+)\]\([^)]*\)', lambda x: x.group(1) or '', m.group(1)) if m else os.path.basename(os.path.dirname(path)) or os.path.basename(path)


class Page:
    def __init__(self, name, title, section, source, text):
        self.name, self.title, self.section, self.source, self.text = name, title, section, source, text


def collect(files):
    """The .md files as pages, each in the first section whose pattern takes it."""
    pages, by_source, names = [], {}, set()
    for f in files:
        if not f.endswith('.md') or f in ('README.md', 'scripture/README.md'):
            continue
        for section, prefix, pattern in SECTIONS:
            m = re.fullmatch(pattern, f)
            if m:
                break
        stem = 'start' if f == 'scripture/manual/README.md' else 'start' if f == 'scripture/developer/README.md' else m.group(1)
        stem = re.sub(r'/README$', '', stem)
        name = slug(f'{prefix}-{stem.replace("/", "-")}')
        if name.lower() in names:
            name = slug(f'{prefix}-' + f[:-3].replace('scripture/', '').replace('/', '-'))
        names.add(name.lower())
        text = read(f)
        p = Page(name, title_of(text, f), section, f, text)
        pages.append(p)
        by_source[f] = p
    return pages, by_source


class Pictures:
    """The pictures the pages use, copied beside them under names of their own."""

    def __init__(self, out):
        self.dir, self.names = os.path.join(out, 'images'), {}
        os.makedirs(self.dir)

    def use(self, path):
        if path not in self.names:
            name = re.sub(r'^scripture/(manual/images/|)', '', path).replace('/', '-')
            shutil.copy(os.path.join(ROOT, path), os.path.join(self.dir, name))
            self.names[path] = name
        return 'images/' + self.names[path]


def shots():
    """scripture/tools/shots.txt: folder -> [(picture, caption)]."""
    where = collections.defaultdict(list)
    for line in read('scripture/tools/shots.txt').split('\n'):
        if not line or line[0] == '#':
            continue
        name, caption, places = line.split('|')[:3]
        picture = f'scripture/manual/images/{name}.png'
        if not os.path.exists(os.path.join(ROOT, picture)):
            continue   # its cell needs a ROM that is not here
        for place in places.split():
            where[place].append((picture, caption))
    return where


def relink(page, by_source, pictures):
    """The page's text with its links leading to the wiki's pages, to pictures beside them, or to the repository."""
    base = os.path.dirname(page.source)

    def target(link, image):
        if re.match(r'[a-z]+:|#', link):
            return link
        path, _, anchor = link.partition('#')
        path = os.path.normpath(os.path.join(base, path.replace('%20', ' ')))
        full = os.path.join(ROOT, path)
        if path in by_source:
            return by_source[path].name + ('#' + anchor if anchor else '')
        if path == 'README.md' or path == 'scripture/README.md':
            return 'Home'
        if path == 'scripture/api':
            return 'Code'
        if not os.path.exists(full):
            problems.append(f'{page.source}: {link} leads nowhere')
            return link
        if path.endswith('.webm'):
            return PLAYER + '#' + os.path.basename(path)[:-5] if PLAYER else RAW + path
        if image or path.endswith(('.avif', '.png', '.jpg', '.svg', '.webp', '.gif')):
            return pictures.use(path)
        return (TREE if os.path.isdir(full) else BLOB) + path.replace(' ', '%20') + ('#' + anchor if anchor else '')

    out, code = [], False
    for line in page.text.split('\n'):
        if re.match(r'\s*(```|~~~)', line):
            code = not code
        elif not code:
            parts = re.split(r'(`[^`]*`(?!\]))', line)   # not inside `code`, unless the code is a link's text
            for i, part in enumerate(parts):
                if i % 2 == 0:
                    parts[i] = re.sub(r'(\]\()(<[^>]+>|[^)\s]+)(\s+"[^"]*")?\)', lambda m: m.group(1) + target(m.group(2).strip('<>'), False) + (m.group(3) or '') + ')', part)
                    parts[i] = re.sub(r'(<img[^>]*src=")([^"]+)(")', lambda m: m.group(1) + target(m.group(2), True) + m.group(3), parts[i])
            line = ''.join(parts)
        out.append(line)
    return '\n'.join(out)


# ---- the source reference -------------------------------------------------------------------------

class Code:
    """What Doxygen knows of the sources, a page for each folder."""

    def __init__(self):
        self.files = {}                                  # path -> (brief, detail)
        self.things = collections.defaultdict(list)      # path -> [(line, kind, name, anchor, element)]
        self.where = {}                                  # refid -> (page, anchor)

    @staticmethod
    def folder(path):
        """The folder whose page a file is on."""
        parts = path.split('/')
        if path.startswith('brain/src/') and len(parts) > 4 and parts[3].isupper():   # an effect's, a synth's, a machine's own
            return '/'.join(parts[:4])
        for depth, start in ((3, 'brain/src/'), (2, 'brain/'), (2, 'limbs/'), (2, 'eyes/')):
            if path.startswith(start):
                return '/'.join(parts[:depth]) if len(parts) > depth else os.path.dirname(path)
        return os.path.dirname(path)

    @staticmethod
    def page_name(folder):
        return slug('Code-' + folder.replace('brain/src/', '').replace('/', '-'))

    def load(self):
        with tempfile.TemporaryDirectory() as tmp:
            conf = read('Doxyfile') + f'\nOUTPUT_DIRECTORY={tmp}\nGENERATE_HTML=NO\nGENERATE_XML=YES\nXML_PROGRAMLISTING=NO\nHAVE_DOT=NO\n' \
                'EXTRACT_ALL=YES\nEXTRACT_PRIVATE=NO\nEXTRACT_STATIC=NO\nEXTRACT_ANON_NSPACES=NO\nWARN_IF_INCOMPLETE_DOC=NO\nWARNINGS=NO\nWARN_LOGFILE=/dev/null\n'
            conf = re.sub(r'^USE_MDFILE_AS_MAINPAGE.*$', '', conf, flags=re.M).replace('*.dox *.md', '*.dox')
            conf = re.sub(r'^INPUT( *)= README.md scripture', r'INPUT\1=', conf, flags=re.M)
            subprocess.run(['doxygen', '-'], input=conf, text=True, cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
            for f in sorted(os.listdir(tmp + '/xml')):
                if f.endswith('.xml') and f != 'index.xml':
                    self.take(ET.parse(f'{tmp}/xml/{f}').getroot().find('compounddef'))

    def place(self, element):
        loc = element.find('location')
        path = os.path.relpath(os.path.join(ROOT, loc.get('file', '')), ROOT) if loc is not None else ''
        return path, int(loc.get('line') or 0) if loc is not None else 0

    def take(self, c):
        if c is None:
            return
        kind, name = c.get('kind'), c.findtext('compoundname')
        if kind == 'file':
            self.files[self.place(c)[0]] = c
        if kind in ('class', 'struct', 'union') and not re.search(r'(^|::)@|anonymous', name):
            path, line = self.place(c)
            self.add(path, line, kind, name, c.get('id'), c)
        if kind in ('namespace', 'file') and '@' not in name:
            for m in c.iter('memberdef'):
                path, line = self.place(m)
                if m.get('kind') in ('function', 'enum') and m.findtext('name') and not (kind == 'file' and m.get('id') in self.where):
                    self.add(path, line, m.get('kind'), (name + '::' if kind == 'namespace' else '') + m.findtext('name'), m.get('id'), m)

    def add(self, path, line, kind, name, ref, element):
        if ref in self.where or path.startswith('..'):
            return
        anchor = re.sub(r'[^\w-]', '', f'{kind} {name}'.lower().replace(' ', '-'))
        self.where[ref] = (self.page_name(self.folder(path)), anchor)
        self.things[path].append((line, kind, name, anchor, element))

    # -- Doxygen's XML as Markdown
    def md(self, e):
        if e is None:
            return ''
        out = [esc(e.text or '')]
        for c in e:
            t = c.tag
            if t == 'para':
                out.append('\n\n' + self.md(c).strip() + '\n\n')
            elif t == 'ref':
                page = self.where.get(c.get('refid')) or self.where.get((c.get('refid') or '').rsplit('_1', 1)[0])
                out.append(f'[{self.md(c)}]({page[0]}#{page[1]})' if page else f'`{plain(c)}`')
            elif t == 'computeroutput':
                out.append(f'`{plain(c)}`')
            elif t in ('emphasis', 'bold'):
                mark = '*' if t == 'emphasis' else '**'
                out.append(mark + self.md(c).strip() + mark)
            elif t in ('itemizedlist', 'orderedlist'):
                items = [' '.join(self.md(i).split()) for i in c.findall('listitem')]
                out.append('\n\n' + '\n'.join(('- ' if t == 'itemizedlist' else '1. ') + i for i in items) + '\n\n')
            elif t == 'parameterlist':
                rows = [f'- `{plain(i.find("parameternamelist")).strip()}`: {" ".join(self.md(i.find("parameterdescription")).split())}' for i in c.findall('parameteritem')]
                out.append('\n\n' + '\n'.join(rows) + '\n\n')
            elif t == 'simplesect':
                word = {'return': 'Returns', 'note': 'Note:', 'warning': 'Warning:', 'see': 'See'}.get(c.get('kind'), '')
                out.append('\n\n' + word + ' ' + ' '.join(self.md(c).split()) + '\n\n')
            elif t in ('programlisting', 'verbatim', 'preformatted'):
                lines = [plain(x) for x in c.findall('codeline')] if t == 'programlisting' else [plain(c).strip('\n')]
                out.append('\n\n```\n' + '\n'.join(lines) + '\n```\n\n')
            elif t == 'table':
                rows = [[' '.join(self.md(x).split()) for x in r.findall('entry')] for r in c.findall('row')]
                if rows:
                    out.append('\n\n' + '\n'.join('| ' + ' | '.join(r) + ' |' + ('\n|' + '---|' * len(r) if i == 0 else '') for i, r in enumerate(rows)) + '\n\n')
            elif t == 'ulink':
                out.append(f'[{self.md(c)}]({c.get("url")})')
            elif t == 'linebreak':
                out.append('\n')
            elif t == 'sp':
                out.append(' ')
            else:
                out.append(self.md(c) or {'ndash': '–', 'mdash': '—', 'nonbreakablespace': ' '}.get(t, ''))
            out.append(esc(c.tail or ''))
        return ''.join(out)

    def words(self, e):
        """Brief and detail in one cell of a table."""
        return ' '.join((self.md(e.find('briefdescription')) + ' ' + self.md(e.find('detaileddescription')) + ' ' + self.md(e.find('inbodydescription'))).split()).replace('|', '\\|')

    def describe(self, e):
        text = self.md(e.find('briefdescription')).strip() + '\n\n' + self.md(e.find('detaileddescription')).strip()
        return re.sub(r'\n{3,}', '\n\n', text).strip()

    def compound(self, e):
        """A class or struct: what it is, then its public members."""
        out = [self.describe(e)]
        bases = [plain(b) for b in e.findall('basecompoundref')]
        if bases:
            out.append('Is a ' + ', '.join(f'`{b}`' for b in bases) + '.')
        rows = []
        for s in e.findall('sectiondef'):
            if not s.get('kind', '').startswith(('public', 'user-defined')):
                continue
            for m in s.findall('memberdef'):
                if m.get('prot') != 'public' or '@' in (m.findtext('name') or '@'):
                    continue
                kind, text = m.get('kind'), self.words(m)
                if kind == 'function':
                    sig = signature(m)
                    if not text and re.search(r'^~|= ?(delete|default)$', m.findtext('name') + (m.findtext('argsstring') or '')):
                        continue
                elif kind == 'enum':
                    sig = 'enum ' + m.findtext('name')
                    text = (text + ' ' + enum_values(self, m)).strip()
                else:
                    sig = f'{plain(m.find("type"))} {m.findtext("name")}'.strip()
                rows.append(f'| `{sig.replace("|", chr(92) + "|")}` | {text} |')
        if rows:
            out.append('| Member | |\n|---|---|\n' + '\n'.join(rows))
        return '\n\n'.join(x for x in out if x)

    def pages(self, where, by_source, pictures):
        folders = collections.defaultdict(list)
        for path in sorted(set(self.files) | set(self.things)):
            if os.path.exists(os.path.join(ROOT, path)) and path.endswith(('.hpp', '.h', '.cpp', '.c', '.inc')):
                folders[self.folder(path)].append(path)
        made = []
        for folder, paths in sorted(folders.items()):
            name = self.page_name(folder)
            out = [f'# {folder}', '']
            readme = re.search(rf'^\| \[{re.escape(folder.split("/")[-1])}\]\([^)]*\) \| (.*) \|$', read('brain/src/README.md'), re.M) if folder.startswith('brain/src/') else None
            if readme:
                out += [re.sub(r'\[([^\]]+)\]\([^)]+\)', r'\1', readme.group(1)) + '.', '']
            doc = by_source.get(f'scripture/brain/cells/{folder.split("/")[-1].lower()}.md')
            if doc:
                out += [f'What it is and how it works: [{doc.title}]({doc.name}).', '']
            for picture, caption in where.get(folder, []):
                out += [f'![{caption}]({pictures.use(picture)})', f'*{caption}*', '']
            out += ['| File | |', '|---|---|']
            for p in paths:
                c = self.files.get(p)
                out.append(f'| [{os.path.relpath(p, folder)}]({BLOB}{p}) | {self.words(c) if c is not None else ""} |')
            out.append('')
            for p in paths:
                things = sorted(self.things.get(p, []), key=lambda t: t[0])
                if not things or p.endswith('.inc'):   # tables: Doxygen takes their rows for functions
                    continue
                out += [f'## {os.path.relpath(p, folder)}', '']
                for line, kind, title, _, e in things:
                    out += [f'### {kind} {title}', '']
                    if kind == 'function':
                        out += [f'`{signature(e)}`', '', self.describe(e)]
                    elif kind == 'enum':
                        out += [self.describe(e), '', enum_values(self, e)]
                    else:
                        out += [self.compound(e)]
                    out += ['', f'[Line {line}]({BLOB}{p}#L{line})', '']
            text = re.sub(r'\n{3,}', '\n\n', '\n'.join(out))
            made.append(Page(name, folder, 'Source', folder, text))
            if len(text.encode()) > LIMIT:
                problems.append(f'{name}: {len(text.encode()) // 1000} kB, more than GitHub renders')
        return made


def esc(text):
    return re.sub(r'([<>*_\[\]])', lambda m: {'<': '&lt;', '>': '&gt;'}.get(m.group(1), '\\' + m.group(1)), text)


def plain(e):
    return "".join(e.itertext()) if e is not None else ""


def signature(m):
    return ' '.join(f'{plain(m.find("type"))} {m.findtext("name")}{m.findtext("argsstring") or ""}'.split())


def enum_values(code, m):
    values = [(v.findtext('name'), code.words(v)) for v in m.findall('enumvalue')]
    return ', '.join(f'`{n}`' + (f' ({w.rstrip(".")})' if w else '') for n, w in values)


# ---- the frame around the pages --------------------------------------------------------------------

def order(pages):
    """Pages of the manual and the guide in the order their first page lists them, the others by title."""
    start = next((p for p in pages if p.name.endswith('-start')), None)
    listed = re.findall(r'\]\(([\w-]+)\)', start.text) if start else []
    rank = {n: i for i, n in reversed(list(enumerate(listed, 1)))}
    return sorted(pages, key=lambda p: (0 if p is start else rank.get(p.name, 999), p.title.lower()))


UNITS = [('MIXER', 'Insert effects'), ('ACID', 'ACID synths'), ('POLY', 'POLY synths'), ('DRUMS', 'Drum machines'), ('LOOP', 'Loops'), ('99E', 'The 99€ rack')]


def first_words(text):
    """The first sentence of the first paragraph of plain words in it, without links and marks; two if the first is short."""
    for part in re.split(r'\n\s*\n', text):
        if re.match(r'\s*([!|\[>#-]|\d+\.|$)', part):
            continue
        words = re.sub(r'!?\[([^\]]*)\]\([^)]*\)', r'\1', ' '.join(part.split()))
        words = re.sub(r'\s*\((?:see|from) [^()]*\)', '', words).replace('**', '').replace('|', '/')
        parts = re.split(r'(?<=[a-zà-ÿ0-9)][.])\s+(?=[A-Z`])', words)
        return (parts[0] if len(parts[0]) > 45 or len(parts) < 2 else ' '.join(parts[:2])).rstrip(':')
    return ''


class Cells:
    """The cells' pages by the page of the instrument they belong to, each with its name on the screen and what it is."""
    def __init__(self, pages):
        self.groups, self.names = [], {}
        said, kind = {}, {}
        for chapter in ('inserts', 'poly', 'acid'):
            text = read(f'scripture/manual/{chapter}.md')
            for head, body in re.findall(r'^#{2,3} (.+)\n((?:(?!#{1,3} ).*\n)*)', text, re.M):
                said[self.key(head)] = first_words(body)
            for row, links in re.findall(r'^\| ([A-Z -]+) \| (\[.*) \|$', text, re.M) if chapter == 'inserts' else []:
                kind.update({self.key(n): row.capitalize() for n in re.findall(r'\[([^\]]+)\]\(#', links)})
        units = collections.defaultdict(list)
        for p in pages:
            stem = os.path.basename(p.source)[:-3]
            folder = next(iter(glob.glob(os.path.join(ROOT, 'brain/src/*', stem.upper()))), '')
            unit = folder.split('/')[-2] if folder else '99E'
            name = re.sub(r'^[\w-]+: ', '', p.title)
            if folder and unit != '99E':
                name = re.sub(r"^(?:the LOOP page's|the|an?) ", '', re.split(r',| insert$', name)[0])
                name = {'valve': 'VALVE', 'pro600': 'PRO-600', 'dexed': 'DEXED', 'virusc': 'VIRUS C', 'ppg': 'PPG WAVE'}.get(stem, name)
            name = name[0].upper() + name[1:]
            what = said.get(self.key(name)) or first_words(p.text)
            self.names[p.name] = name
            units[unit].append((kind.get(self.key(name), ''), name, p, what, f'Code-{unit}-{slug(stem.upper())}' if folder else ''))
        for unit, title in UNITS:
            if units[unit]:
                self.groups.append((title, sorted(units.pop(unit), key=lambda c: c[1].lower())))
        problems.extend(f'cells of {u} have no heading: add it to UNITS' for u, c in units.items() if c)

    @staticmethod
    def key(name):
        return re.sub(r'[^a-z0-9]', '', name.lower())


def sidebar(groups, cells):
    out = ['**[Home](Home)**', '']
    for section, pages in groups:
        opened = ' open' if section in ('User manual', 'Developer guide') else ''
        out += [f'<details{opened}><summary><b>{section}</b></summary>', '']
        if section == 'Cells':
            for title, rows in cells.groups:
                out += [f'**{title}**', ''] + [f'- [{name}]({p.name})' for _, name, p, _, _ in rows] + ['']
        else:
            out += [f'- [{p.title.removeprefix("brain/src/")}]({p.name})' for p in pages] + ['']
        out += ['</details>', '']
    return '\n'.join(out)


def home(groups, cells):
    """The first page: every page of the wiki on a line of its own, with a word on what it is where there is one."""
    out = [read('README.md').split('\n| Folder')[0].strip(), '']
    known = {p.name for _, pages in groups for p in pages}
    for section, pages in groups:
        out += [f'## {section}', '']
        if section == 'Cells':
            out += ['The effects, synths and machines, each a program of its own.', '']
            for title, rows in cells.groups:
                kinds, code = any(r[0] for r in rows), any(r[4] in known for r in rows)
                out += [f'### {title}', '', '| Name |' + (' Kind |' if kinds else '') + ' What it is |' + (' Code |' if code else ''), '|---|' + '---|' * (1 + kinds + code)]
                for kind, name, p, what, source in rows:
                    out.append(f'| [{name}]({p.name}) |' + (f' {kind} |' if kinds else '') + f' {what} |' + ((f' [source]({source}) |' if source in known else ' |') if code else ''))
                out.append('')
        elif section == 'Notes beside the code':
            out += ['| Folder | Note |', '|---|---|']
            out += [f'| `{os.path.dirname(p.source)}` | [{p.title}]({p.name}) |' for p in sorted(pages, key=lambda p: p.source.lower())] + ['']
        elif section == 'Source':   # a unit's folders under the unit
            what = dict(re.findall(r'^\| \[([^\]]+)\]\([^)]*\) \| (.*) \|$', read('brain/src/README.md'), re.M))
            listed = {r[4] for _, rows in cells.groups for r in rows}
            out += ['The folders of the code. The cells\' own are in the tables above, under Code.', '']
            for p in pages:
                if p.name in listed:
                    continue
                parts = p.title.removeprefix('brain/src/').split('/')
                inner = p.title.startswith('brain/src/') and len(parts) > 1
                words = '' if inner or not p.title.startswith('brain/src/') else re.sub(r'\[([^\]]+)\]\([^)]+\)', r'\1', what.get(parts[0], ''))
                words = re.sub(rf'^{re.escape(parts[0])}: ', '', words)
                out.append(('  ' if inner else '') + f'- [{parts[-1] if p.title.startswith("brain/src/") else p.title}]({p.name})' + (f': {words}' if words else ''))
            out.append('')
        else:
            out += [f'- [{p.title}]({p.name})' for p in pages] + ['']
    return '\n'.join(out)


def main():
    a = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    a.add_argument('--out', default=os.path.join(ROOT, 'build', 'wiki'))
    a.add_argument('--no-code', action='store_true')
    a.add_argument('--check', action='store_true')
    o = a.parse_args()
    if os.path.isdir(o.out):
        if set(os.listdir(o.out)) - {'.git'} and not os.path.exists(os.path.join(o.out, '_Sidebar.md')):
            sys.exit(f'{o.out} holds something that is not a wiki: not touched')
        for f in os.listdir(o.out):   # a clone's .git stays
            if f != '.git':
                p = os.path.join(o.out, f)
                shutil.rmtree(p) if os.path.isdir(p) else os.remove(p)
    os.makedirs(o.out, exist_ok=True)
    pages, by_source = collect(git_files())
    cells = Cells([p for p in pages if p.section == 'Cells'])   # before the links in them are the wiki's
    pictures, where = Pictures(o.out), shots()
    for p in pages:
        p.text = relink(p, by_source, pictures)
        cell = re.fullmatch(r'scripture/brain/cells/([\w]+)\.md', p.source)
        if cell:   # its panel under the title, and the way to its code
            source = next(iter(glob.glob(os.path.join(ROOT, 'brain/src/*', cell.group(1).upper()))), '').replace(ROOT + '/', '')
            shown = ''.join(f'\n![{c}]({pictures.use(i)})\n' for i, c in where.get(source, [])[:1])
            code = '' if o.no_code or not source else f'\nIts code: [{source}]({Code.page_name(source)}).\n'
            p.text = re.sub(r'^(# .*\n)', lambda m: m.group(1) + shown + code, p.text, count=1, flags=re.M)
    if not o.no_code:
        code = Code()
        code.load()
        pages += code.pages(where, by_source, pictures)
    names = collections.Counter(p.name.lower() for p in pages)
    problems.extend(f'two pages are called {n}' for n, c in names.items() if c > 1)
    groups = [(s, order([p for p in pages if p.section == s])) for s in [x[0] for x in SECTIONS] + ['Source']]
    groups = [(s, g) for s, g in groups if g]
    known = {p.name for p in pages} | {'Home'}
    for p in pages:
        for link in re.findall(r'\]\(([\w€+.-]+)(?:#[^)]*)?\)', p.text if p.section == 'Source' else ''):
            if link not in known:
                problems.append(f'{p.name}: no page {link}')
        with open(os.path.join(o.out, p.name + '.md'), 'w', encoding='utf-8') as f:
            f.write(p.text)
    for name, text in (('Home', home(groups, cells)), ('_Sidebar', sidebar(groups, cells)), ('_Footer', 'Made by `scripture/tools/wiki.py` from the repository: change the files there, not these pages.')):
        with open(os.path.join(o.out, name + '.md'), 'w', encoding='utf-8') as f:
            f.write(text + '\n')
    size = sum(os.path.getsize(os.path.join(d, f)) for d, _, fs in os.walk(o.out) for f in fs if '.git' not in d)
    print(f'{len(pages) + 1} pages, {len(pictures.names)} pictures, {size / 1e6:.1f} MB in {o.out}')
    for p in sorted(set(problems)):
        print('  ' + p, file=sys.stderr)
    sys.exit(1 if o.check and problems else 0)


if __name__ == '__main__':
    main()
