// partials.frag - the PARTIALS synth's VJ loop. Partial n is a dot on a log spiral
// (one turn an octave, so a pitch class is an angle and its colour); its brightness
// is that partial's level, u_part[n-1], streamed by the core. The core's grabber reads
// the same spots off the composite picture and feeds them back as the partials'
// outside levels (the synth's FEEDBACK knob), so whatever happens to the picture on
// its way (a video mixer, a camera at the screen, Spin) reshapes the sound.
// The geometry must stay the same as Additive::videoSpot on the core.
precision mediump float;

uniform vec2  u_resolution;
uniform float u_time;
uniform float u_part[32];   // partial n's level, -60..0 dB as 0..1
uniform float u_f0;         // the fundamental, Hz: the colours are the partials' pitch classes

uniform float p_spin;   // @param 0.0 1.0 0.0 Spin
uniform float p_size;   // @param 0.5 2.0 1.0 Size
uniform float p_glow;   // @param 0.0 1.0 0.35 Glow
uniform float p_line;   // @param 0.0 1.0 0.25 Spiral

const float TAU = 6.2831853;

vec3 hue(float h) {
    return clamp(abs(fract(h + vec3(0.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0) - 1.0, 0.0, 1.0);
}

// partial n's spot, in uv (x 0..aspect, y 0..1 downwards)
vec2 spot(float n, float aspect, float turn) {
    float o = log2(n);
    float r = 0.06 + 0.076 * o, a = TAU * (o + turn);
    return vec2(0.5 * aspect + r * sin(a), 0.5 - r * cos(a));
}

void main() {
    float aspect = u_resolution.x / u_resolution.y;
    vec2 uv = vec2(gl_FragCoord.x / u_resolution.y, 1.0 - gl_FragCoord.y / u_resolution.y);
    vec2 d = uv - vec2(0.5 * aspect, 0.5);
    float turn = u_time * p_spin * 0.25;
    float key = u_f0 > 0.0 ? log2(u_f0 / 440.0) + 0.75 : 0.0;   // 0 = C, as the core's SPECTRUM

    // which arm of the spiral this pixel is nearest, and the partials near it there
    float rad = length(d);
    float phi = fract(atan(d.x, -d.y) / TAU - turn);
    float orad = (rad - 0.06) / 0.076;
    float o = floor(orad - phi + 0.5) + phi;
    float n0 = floor(exp2(clamp(o, 0.0, 5.0)) + 0.5);

    // the three candidates' levels (a uniform array takes only loop indices in GLSL ES 1.00)
    float la = 0.0, lb = 0.0, lc = 0.0;
    for (int k = 0; k < 32; k++) {
        float n = float(k + 1);
        float v = u_part[k];
        la += n == n0 - 1.0 ? v : 0.0;
        lb += n == n0       ? v : 0.0;
        lc += n == n0 + 1.0 ? v : 0.0;
    }

    vec3 col = vec3(0.0);
    float core = 0.016 * p_size, halo = 0.022 * p_size;   // halo: gone before the next arm
    for (int j = 0; j < 3; j++) {
        float n = n0 + float(j) - 1.0;
        if (n < 1.0 || n > 32.0) continue;
        float l = j == 0 ? la : (j == 1 ? lb : lc);
        float dist = length(uv - spot(n, aspect, turn));
        float c = 1.0 - smoothstep(core * 0.6, core, dist);
        float g = exp(-dist * dist / (halo * halo)) * p_glow;
        col += l * (vec3(c) + g * hue(key + log2(n)));
    }

    // the spiral itself, faint, so the empty picture still shows where the partials live
    float arm = abs(orad - o) * 0.076;
    if (o > -0.5 && o < 5.3) col += p_line * 0.12 * (1.0 - smoothstep(0.0, 0.004, arm)) * hue(key + phi);

    gl_FragColor = vec4(min(col, 1.0), 1.0);
}
