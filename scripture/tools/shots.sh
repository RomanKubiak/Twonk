#!/usr/bin/env bash
# Makes the manual's pictures from scripture/tools/shots.txt with the desktop build, headless:
#   brain/build.sh host && scripture/tools/shots.sh [name...]     -> scripture/manual/images/<name>.png
# SHOTS=dir puts them elsewhere, JOBS=3 is how many at once.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); root=$(cd "$here/../.." && pwd)
export root out=${SHOTS:-$root/scripture/manual/images}; export brain=$root/brain image=twonk-core-build:latest
mkdir -p "$out" "$brain/build/shots"
one() {
    IFS='|' read -r name _ _ env args <<< "$1"
    tmp=build/shots/man-$name; rm -f "$brain/$tmp.bmp"*
    podman run --rm --userns=keep-id -v "$brain":/src -v "$brain/../limbs/evolver":/evolver:ro -v "$brain/ctrlr6":/ctrlr6:ro -v "$root/eyes/shaders":/shaders:ro -w /src \
        -e SDL_VIDEODRIVER=dummy -e SDL_RENDER_DRIVER=software "$image" \
        bash -c "env HOME=/tmp $env timeout 100 build/host/twonk --screenshot $tmp.bmp --fresh --size 1920x1080 $args" > "$brain/$tmp.txt" 2>&1 || true
    # TWONK_STRIP: the strip's own picture is the one wanted
    [ -s "$brain/$tmp.bmp.strip.bmp" ] && convert "$brain/$tmp.bmp.strip.bmp" -rotate 270 "$brain/$tmp.bmp"
    if [ -s "$brain/$tmp.bmp" ]; then convert "$brain/$tmp.bmp" -colors 128 -define png:compression-level=9 "$out/$name.png"; rm -f "$brain/$tmp.bmp"*; echo "$name"
    else echo "$name: NO PICTURE, see brain/$tmp.txt" >&2; fi
}
export -f one
if [ $# -gt 0 ]; then pick=$(for n in "$@"; do grep -E "^$n\|" "$here/shots.txt" || echo "no such picture: $n" >&2; done)
else pick=$(grep -vE '^(#|$)' "$here/shots.txt"); fi
xargs -d '\n' -P "${JOBS:-3}" -I{} bash -c 'one "$1"' _ {} <<< "$pick"
