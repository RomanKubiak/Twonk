// groove.frag - track-reactive hex field for zeroapp on the Raspberry Pi Zero.
//
// Design language matches the groovecan core UI: pointy-top hexagons (a vertex at
// top/bottom, flat left/right sides), the same tiling the RPi3B software draws its
// steps and buttons with. The rings of the grid follow the sequencer's eight track
// lanes - the first lane (the kick) in the middle, the later ones toward the edges -
// and the whole field breathes with every hit, so it reads well through the soft
// analog-composite output of a CRT.
//
// Uniforms: u_resolution, u_time from zeroapp; u_hit and u_trk0..7 (decaying trigger
// envelopes) streamed by the 3B over OSC. They are 0 with nothing connected, so the
// field still shimmers on its own. GLES2-safe: constant loop bounds, mediump floats.

#ifdef GL_ES
precision mediump float;
#endif

uniform vec2  u_resolution;
uniform float u_time;
uniform float u_hit;                       // any track firing
uniform float u_trk0, u_trk1, u_trk2, u_trk3, u_trk4, u_trk5, u_trk6, u_trk7;

uniform float p_zoom;    // @param 3.0 12.0 7.0 Zoom
uniform float p_react;   // @param 0.0 3.0 1.6 React
uniform float p_idle;    // @param 0.0 0.4 0.12 Idle
uniform float p_pump;    // @param 0.0 3.0 1.0 Pump

// ---- track helpers -------------------------------------------------------
// A lane's envelope at a position 0 (first lane) .. 1 (last), blended between the two
// nearest lanes so the rings flow into one another instead of stepping.
float lane(int i) {
    if (i <= 0) return u_trk0;
    if (i == 1) return u_trk1;
    if (i == 2) return u_trk2;
    if (i == 3) return u_trk3;
    if (i == 4) return u_trk4;
    if (i == 5) return u_trk5;
    if (i == 6) return u_trk6;
    return u_trk7;
}

float tracks(float f) {
    float x = clamp(f, 0.0, 1.0) * 7.0;
    float i = floor(x);
    return mix(lane(int(i)), lane(int(i) + 1), x - i);
}

// Overall activity: the strongest lane, or the global hit.
float level() {
    float m = max(max(max(u_trk0, u_trk1), max(u_trk2, u_trk3)), max(max(u_trk4, u_trk5), max(u_trk6, u_trk7)));
    return max(m, u_hit);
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

    float lvl = level();

    // gentle beat-driven zoom so the whole field pumps with the track
    float zoom = p_zoom - (lvl * 1.5 + u_hit * 0.8) * p_pump;
    vec2 p = uv.yx * zoom;                   // .yx -> pointy-top

    vec4 hc = hexCoords(p);
    vec2 gv = hc.xy;
    vec2 id = hc.zw;

    // map each cell to a track lane by its distance from centre: the first lane in the
    // middle, the last toward the edges - the sequencer as rings of hexes
    float ring = length(id) / zoom;          // 0 at centre .. ~0.5 at edges
    float band = clamp(ring * 1.8, 0.0, 1.0);
    float e = tracks(band);

    // a little life even in silence, plus per-cell twinkle
    float idle = p_idle * (1.0 + 0.66 * sin(u_time * 1.3 + hash(id) * 6.2831));
    float amp = max(e * p_react, idle);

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
