#!/usr/bin/env python3
"""A compiler command of several sources, done side by side: cxx.py JOBS g++ FLAGS -o OUT A.cpp B.cpp X.a -lY

g++ alone compiles the sources of one command one after another. This compiles each to an object of its
own under obj/, then links. An object is kept and used again, by any test that compiles the same file
with the same flags, until the file or a header it includes changes. However many of these run at once
(make -j), no more than JOBS compilers do.
"""
import fcntl
import glob
import hashlib
import os
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor

SOURCES = ('.cpp', '.cc')


def carried(source):
    """What @p source takes in by .incbin, which -MMD does not see: it says so in a line "// carries: PATTERN"."""
    with open(source, encoding='utf-8', errors='replace') as f:
        patterns = [line.split(':', 1)[1].strip() for line in f if line.startswith('// carries:')]
    return [n for p in patterns for n in glob.glob(os.path.join(os.path.dirname(source), p))]


def fresh(obj, deps, source):
    """Whether @p obj is newer than everything it was made from."""
    try:
        made = os.stat(obj).st_mtime_ns
        with open(deps, encoding='utf-8') as f:
            names = f.read().replace('\\\n', ' ').split(':', 1)[1].split()
        return all(os.stat(n).st_mtime_ns < made for n in names + carried(source))
    except (OSError, IndexError):
        return False


def slot(jobs):
    """One of the JOBS places to compile in, shared by every cxx.py there is; closing it gives it back."""
    while True:
        for k in range(jobs):
            f = open(f'obj/slot{k}', 'w')
            try:
                fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
                return f
            except BlockingIOError:
                f.close()
        time.sleep(0.02)


def build(compiler, flags, source, jobs):
    """The object of @p source, compiled if need be: (its path, whether that worked, what was said)."""
    key = hashlib.sha1('\0'.join([compiler, *flags, os.path.abspath(source)]).encode()).hexdigest()[:16]
    stem = f'obj/{os.path.basename(source)}.{key}'
    obj, deps = stem + '.o', stem + '.d'
    with open(stem + '.lock', 'w') as lock:   # another test may want the same one now: it waits, then finds it made
        fcntl.flock(lock, fcntl.LOCK_EX)
        if fresh(obj, deps, source):
            return obj, True, ''
        with slot(jobs):
            began = time.time_ns()
            done = subprocess.run([compiler, *flags, '-MMD', '-MF', deps, '-c', source, '-o', obj + '.new'],
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace')
        if done.returncode == 0:
            os.utime(obj + '.new', ns=(began, began))   # a file saved while it compiled counts as newer
            os.replace(obj + '.new', obj)
        return obj, done.returncode == 0, done.stdout


def main():
    jobs, compiler, args = max(int(sys.argv[1]), 1), sys.argv[2], sys.argv[3:]
    at = args.index('-o')
    out = args[at + 1]
    args = args[:at] + args[at + 2:]
    sources = [a for a in args if a.endswith(SOURCES)]
    libraries = [a for a in args if a.endswith(('.a', '.o')) or a.startswith('-l')]
    flags = [a for a in args if a not in sources and a not in libraries]
    os.makedirs('obj', exist_ok=True)
    with ThreadPoolExecutor(max(len(sources), 1)) as pool:
        made = list(pool.map(lambda s: build(compiler, flags, s, jobs), sources))
    for _, _, said in made:
        sys.stdout.write(said)
    if not all(ok for _, ok, _ in made):
        return 1
    return subprocess.run([compiler, *flags, '-o', out, *(obj for obj, _, _ in made), *libraries]).returncode


sys.exit(main())
