// FUJI STREAM: over a mirror of triangles towards Mount Fuji and its sun.
// After the Shadertoy original in heavy/fuji_stream.frag, which felt its way in up to 500 steps. Here the
// ground is looked at only where a row of its corners stands, and is flat between two of them.
#extension GL_OES_standard_derivatives : enable
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif

uniform vec2  u_resolution;
uniform float u_time;    // wraps at 8 pi: what moves comes round in that time
uniform float u_hit;     // any track's trigger, from the 3B

uniform float p_speed;   // @param 0.0 4.0 1.0 Speed
uniform float p_bright;  // @param 0.0 2.0 1.0 Bright
uniform float p_beat;    // @param 0.0 1.0 0.3 Beat
uniform float p_hills;   // @param 0.0 2.0 1.0 Hills
uniform float p_wave;    // @param 0.0 1.0 0.5 Wave

float hash(vec2 i) { return fract(sin(dot(i, vec2(2.7, 4.1))) * 43.7); }
float t;

float corner(float i, float row, float shift)
{
    float x = abs((i - shift) * 1.0), up = smoothstep(1.0, 9.0, x), r = hash(vec2(i, row));
    float wave = 1.0 - p_wave * pow(0.5 + 0.5 * sin(row * 0.6283 - t), 6.0) * 0.8;
    return up * r * sqrt(r) * 2.2 * p_hills * wave;
}

vec3 heaven(vec2 d, float detail)   // d: aside and up for a step ahead
{
    vec3 haze = vec3(0.4, 0.5, 0.8), pink = vec3(0.86, 0.22, 0.52);
    float fog = exp2(-4.6 * abs(d.y));
    vec3 c = mix(vec3(0.33, 0.1, 0.36), haze, fog);
    float r = length(d - vec2(0.0, 0.17 + 0.03 * sin(t * 0.25)));
    float slit = 3.0 * sin((d.y + t * 0.05) * 90.0) + clamp(d.y * 22.0 - 1.4, -6.0, 6.0);
    c = mix(c, pink, smoothstep(0.335, 0.32, r) * clamp(slit, 0.0, 1.0));
    c += pink * smoothstep(0.75, 0.0, r) * (0.35 + 0.6 * p_beat * u_hit);
    if (detail > 0.5) {   // stars
        vec2 cell = floor(d * 26.0), in_ = fract(d * 26.0) - 0.5;
        float star = hash(cell);
        c += smoothstep(0.8, 1.0, star) * smoothstep(0.14, 0.02, length(in_ + 0.6 * (fract(star * 7.0) - 0.5))) * clamp(d.y * 3.0, 0.0, 1.0);
    }
    // the mountain: its slopes, its snow
    float slope = 0.185 - d.y - max(abs(d.x) - 0.035, 0.0) * 0.62;
    float in_ = smoothstep(0.0, 0.006, slope) * step(0.0, d.y);
    vec3 rock = mix(vec3(0.15), vec3(1.0), smoothstep(0.0, 0.01, d.y - 0.115 + 0.012 * sin(d.x * 75.0 + 2.0)));
    rock = mix(vec3(0.0, 0.5, 0.8), rock, smoothstep(0.0, 0.012, slope));
    rock = mix(rock, haze, fog * fog * 0.75);
    return mix(c, rock, in_);
}

void main()
{
    t = u_time * p_speed;
    vec2 d = (gl_FragCoord.xy * 2.0 - u_resolution) / u_resolution.y * 0.75;
    float along = t * 3.97887, first = floor(along), into = along - first;   // 100 rows in 8 pi seconds

    float z = 0.0, was = 1.0, before = 0.0, h = 0.0;
    if (d.y < 0.12) {
        // past the last row it is flat. Said before the loop: asked after it, "nothing met?" is always yes on lima
        if (d.y < -0.02) z = min(-1.0 / d.y, 40.0);
        for (int i = 1; i <= 13; i++) {
            float far = float(i) - into, row = mod(first + float(i), 20.0), shift = 0.5 * mod(row, 2.0);
            float x = d.x * far + shift, k = floor(x);
            float ground = mix(corner(k, row, shift), corner(k + 1.0, row, shift), x - k), now = 1.0 + d.y * far - ground;
            if (now < 0.0) { float m = was / (was - now); z = mix(before, far, m), h = 1.0 + d.y * z; break; }
            was = now, before = far;
        }
    }
    vec3 c;
    if (z > 0.0) {
        float zz = z + into, x = d.x * z;
        vec3 g = vec3(zz, x + 0.5 * zz, x - 0.5 * zz) + vec3(0.0, 0.5, 0.5) * mod(first, 2.0), w = fwidth(g);
        vec3 l = abs(fract(g + 0.5) - 0.5), on = (1.0 - smoothstep(vec3(0.012), vec3(0.02) + w * 1.2, l)) * clamp(1.2 - 1.6 * w, 0.0, 1.0);
        float line = max(on.x, max(on.y, on.z)), hill = clamp(h * 3.0, 0.0, 1.0);
        float facet = hash(mod(floor(g.yz) + first, 16.0) + 0.5);
        vec3 mirror = heaven(vec2(d.x, abs(d.y) + 0.03 + hill * facet * 0.3), 0.0);
        float edge = 1.0 / (1.0 + 7.0 * abs(d.y));   // the flatter it is looked at, the more it mirrors
        vec3 stone = mix(vec3(0.07, 0.05, 0.16), vec3(0.1, 0.16, 0.6) * (0.5 + 0.8 * facet), hill);
        c = mix(stone, mirror, edge * edge * mix(1.0, 0.45, hill));
        c = mix(c, vec3(0.02, 0.62, 0.6) * (1.0 + p_beat * u_hit), line);
        vec3 back = mix(vec3(0.33, 0.1, 0.36), vec3(0.4, 0.5, 0.8), exp2(-4.6 * abs(d.y)));
        c = mix(back, c, exp2(-z * vec3(0.05, 0.05, 0.09)));
    } else c = heaven(d, 1.0);
    gl_FragColor = vec4(c * p_bright, 1.0);
}
