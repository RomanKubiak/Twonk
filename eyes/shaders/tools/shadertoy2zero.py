#!/usr/bin/env python3
"""Convert a Shadertoy shader into a zeroapp shader (GLSL ES 1.00, the Pi Zero's GPU).

    python3 -I shadertoy2zero.py in.frag [out.frag]     # out defaults to in (converted in place)

What it does:
  - adds the precision header and the zeroapp uniforms (u_resolution, u_time, u_hit);
  - maps iTime, iResolution, iDate, iMouse and iFrame onto them;
  - texture() -> texture2D(), and a round() where the shader uses it (ES 1.00 has none);
  - wraps mainImage() in a main() writing gl_FragColor;
  - adds three knobs for the 3B's VIDEO tab: SPEED (time), BRIGHT and BEAT (a flash on any hit);
    their defaults leave the shader looking as it did.
Then it compiles the result with glslangValidator and prints what still needs a hand: integer
'%', loops whose bounds are not constant (ES 1.00 wants them constant), iChannel textures, ...
A file that already has a main() is left alone.
"""
import re
import shutil
import subprocess
import sys

HEADER = """// Converted from Shadertoy for zeroapp (GLSL ES 1.00) by eyes/shaders/tools/shadertoy2zero.py.
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif

uniform vec2  u_resolution;
uniform float u_time;
uniform float u_hit;     // any track's trigger, from the 3B

uniform float p_speed;   // @param 0.0 4.0 1.0 Speed
uniform float p_bright;  // @param 0.0 2.0 1.0 Bright
uniform float p_beat;    // @param 0.0 1.0 0.0 Beat

#define iTime (u_time * p_speed)
#define iResolution vec3(u_resolution, 1.0)
#define iDate vec4(0.0, 0.0, 0.0, iTime)
#define iMouse vec4(0.0)
#define iFrame int(iTime * 60.0)
"""

ROUND = """
// ES 1.00 has no round()
float round(float x) { return floor(x + 0.5); }
vec2 round(vec2 x) { return floor(x + 0.5); }
vec3 round(vec3 x) { return floor(x + 0.5); }
vec4 round(vec4 x) { return floor(x + 0.5); }
"""

FOOTER = """
void main()
{
    vec4 color = vec4(0.0, 0.0, 0.0, 1.0);
    mainImage(color, gl_FragCoord.xy);
    gl_FragColor = vec4(color.rgb * p_bright * (1.0 + p_beat * u_hit), 1.0);
}
"""


def convert(source):
    if re.search(r"\bvoid\s+main\s*\(", source):
        return None  # already a zeroapp shader
    body = re.sub(r"\btexture\s*\(", "texture2D(", source)
    extra = ROUND if re.search(r"\bround\s*\(", body) else ""
    return HEADER + extra + "\n" + body.rstrip() + "\n" + FOOTER


def check(path):
    tool = shutil.which("glslangValidator")
    if not tool:
        print("  (glslangValidator not found: not checked)")
        return True
    out = subprocess.run([tool, "-S", "frag", path], capture_output=True, text=True)
    errors = [l for l in out.stdout.splitlines() if l.startswith("ERROR")]
    for line in errors:
        print("  " + line)
    return not errors


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    src, dst = argv[1], argv[2] if len(argv) > 2 else argv[1]
    with open(src) as f:
        converted = convert(f.read())
    if converted is None:
        print(f"{src}: already has a main(), left alone")
        return 0 if check(src) else 1
    with open(dst, "w") as f:
        f.write(converted)
    ok = check(dst)
    print(f"{dst}: {'compiles' if ok else 'needs hand fixes (above)'}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
