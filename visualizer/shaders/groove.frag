// groove.frag - audio-reactive hex visualizer for glslViewer on a Raspberry Pi Zero.
//
// Design language matches the groovecan core UI: pointy-top hexagons (a vertex at
// top/bottom, flat left/right sides), the same tiling the RPi3B software draws its
// steps and buttons with. The grid pulses per-cell to the audio spectrum and the
// whole field breathes with the overall level, so it reads well through the soft
// analog-composite output of a CRT.
//
// Written in glslViewer's native uniform conventions (NOT Shadertoy mainImage):
//   u_resolution   vec2       viewport size in pixels
//   u_time         float      seconds since start
//   u_tex0         sampler2D  the --audio capture device (FFT + waveform rows)
// To port a Shadertoy shader here: fragCoord -> gl_FragCoord.xy, iResolution ->
// u_resolution, iTime -> u_time, iChannel0 (audio) -> u_tex0, and write gl_FragColor
// instead of returning through mainImage's out param.
//
// GLES2-safe: texture2D (not texture), no non-constant loop bounds, mediump floats.

#ifdef GL_ES
precision mediump float;
#endif

uniform vec2  u_resolution;
uniform float u_time;
uniform sampler2D u_tex0;   // audio texture; .x holds the sample

// Optional OSC uniforms streamed by the 3B core (default to 0 when no sender is
// connected, so the shader still works stand-alone on just the audio texture).
uniform float u_hit;        // decaying global trigger envelope (any track firing)

// ---- audio helpers -------------------------------------------------------
// The audio texture carries an FFT magnitude row and a waveform row. glslViewer's
// exact row layout is version-dependent, so sample two heights and take the
// stronger: this stays correct whichever row is the spectrum, and degrades to a
// still-animating (time-only) visual when no audio device is attached (texture 0).
float spectrum(float f) {
    f = clamp(f, 0.0, 1.0);
    float a = texture2D(u_tex0, vec2(f, 0.25)).x;
    float b = texture2D(u_tex0, vec2(f, 0.75)).x;
    // waveform row sits around 0.5; fold it to an energy so it reads like magnitude
    b = abs(b - 0.5) * 2.0;
    return max(a, b);
}

// Broadband level: average a handful of low/mid bins (where musical energy lives).
float level() {
    float s = 0.0;
    s += spectrum(0.02);
    s += spectrum(0.06);
    s += spectrum(0.12);
    s += spectrum(0.22);
    s += spectrum(0.35);
    return s * 0.2;
}

// ---- pointy-top hex grid -------------------------------------------------
// Classic flat-top machinery evaluated on swapped axes (.yx) so the hexagons come
// out pointy-top on screen, matching the core's angle=(i+0.5)*PI/3 orientation.
vec4 hexCoords(vec2 p) {
    vec2 r = vec2(1.0, 1.7320508);          // 1, sqrt(3)
    vec2 h = r * 0.5;
    vec2 a = mod(p, r) - h;
    vec2 b = mod(p - h, r) - h;
    vec2 gv = dot(a, a) < dot(b, b) ? a : b; // local coords within the cell
    vec2 id = p - gv;                        // cell centre (unique per cell)
    return vec4(gv, id);
}

// Distance from cell-local point to the nearest hex edge (0 at centre, 0.5 at edge).
float hexEdge(vec2 p) {
    p = abs(p);
    return 0.5 - max(dot(p, vec2(0.8660254, 0.5)), p.x);
}

// cheap per-cell hash for variation
float hash(vec2 p) {
    return fract(sin(dot(p, vec2(41.3, 289.1))) * 43758.5453);
}

void main() {
    // centre + aspect-correct; scale sets how many hex rings fill the screen
    vec2 uv = (gl_FragCoord.xy - 0.5 * u_resolution.xy) / u_resolution.y;

    float lvl = max(level(), u_hit * 0.6);   // OSC beat kicks in even if audio is quiet

    // gentle beat-driven zoom so the whole field pumps with the track
    float zoom = 7.0 - lvl * 1.5 - u_hit * 0.8;
    vec2 p = uv.yx * zoom;                   // .yx -> pointy-top

    vec4 hc = hexCoords(p);
    vec2 gv = hc.xy;
    vec2 id = hc.zw;

    // map each cell to a frequency band by its distance from centre: bass in the
    // middle, highs toward the edges - a radial spectrum analyser made of hexes
    float ring = length(id) / zoom;          // 0 at centre .. ~0.5 at edges
    float band = clamp(ring * 1.8, 0.0, 1.0);
    float e = spectrum(band * band);         // perceptual-ish: squash the low end

    // a little life even in silence, plus per-cell twinkle
    float idle = 0.12 + 0.08 * sin(u_time * 1.3 + hash(id) * 6.2831);
    float amp = max(e * 1.6, idle);

    // draw the hex: bright thin rim, soft fill that swells with amp
    float edge = hexEdge(gv);
    float rim = smoothstep(0.03, 0.0, abs(edge - 0.06));          // crisp border line
    float fill = smoothstep(0.5, 0.0, edge) * amp;               // body glow

    // palette: deep indigo background -> cyan -> magenta accents on peaks (CRT-friendly)
    vec3 bg   = vec3(0.02, 0.03, 0.06);
    vec3 cool = vec3(0.10, 0.80, 0.95);
    vec3 hot  = vec3(1.00, 0.25, 0.70);
    vec3 cell = mix(cool, hot, clamp(amp * 0.9, 0.0, 1.0));

    vec3 col = bg;
    col += cell * fill * 1.2;
    col += cell * rim * (0.5 + amp);

    // OSC beat flash: a brief bloom on every trigger
    col += cool * u_hit * 0.15;

    // subtle vignette keeps the CRT corners from blooming
    col *= 1.0 - 0.35 * dot(uv, uv);

    gl_FragColor = vec4(col, 1.0);
}
