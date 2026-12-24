// SYNTHWAVE HILL DRIVE: low over rolling hills with a fine grid on them.
// After the Shadertoy original in heavy/synthwave_hill_drive.frag (320 steps, four times a pixel); here
// the hills are sines and are found in 17.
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
uniform float p_grid;    // @param 0.0 1.0 0.5 Grid

const vec4 KX = vec4(0.31, -0.42, 0.83, -0.67), KZ = vec4(0.3333, 0.75, 1.0833, 1.4167), AMP = vec4(0.42, 0.32, 0.24, 0.14);
vec4 phase;

void main()
{
    float t = u_time * p_speed;
    vec2 q = gl_FragCoord.xy / u_resolution, d = (gl_FragCoord.xy - 0.5 * u_resolution) / u_resolution.y;
    d.y -= 0.125;
    phase = mod(t * vec4(1.0, 2.25, 3.25, 4.25) + vec4(0.0, 1.7, 3.9, 5.1), 6.28319);   // KZ, three steps a second

    float high = 2.4 + 0.3 * sin(t * 0.25);
    float up = max(1.0 - abs(d.y), 0.0);
    vec3 sky = mix(vec3(0.5, 0.14, 0.46), vec3(0.84, 0.42, 0.7), up * up * up);
    vec2 s = d - vec2(0.0, 0.3 + 0.04 * sin(t * 0.25));
    float sun = length(s);
    sky += vec3(0.3, 0.22, 0.05) * exp2(-5.0 * sun) * (1.0 + 2.0 * p_beat * u_hit);
    sky = mix(sky, vec3(0.88, 0.84, 0.66), smoothstep(0.034, 0.029, sun));

    vec3 c = sky;
    if (d.y < 0.0) {
        float z = 0.0, was = high, before = 0.0, a = 2.6, now = 0.0;
        for (int i = 0; i < 17; i++) {
            now = high + d.y * a - p_hills * dot(sin(KX * (d.x * a) + KZ * a + phase), AMP);
            if (now < 0.0) { z = mix(before, a, was / (was - now)); break; }
            was = now, before = a, a *= 1.2;
        }
        if (z > 0.0) {
            vec4 slope = cos(KX * (d.x * z) + KZ * z + phase) * AMP * p_hills;
            vec3 n = normalize(vec3(-dot(slope, KX), 1.0, -dot(slope, KZ)));
            // the crests, seen along their backs, catch the sky: how much flatter than level ground?
            float crest = 1.0 - smoothstep(0.0, 0.8, -dot(vec3(d, 1.0), n) / (0.02 - d.y));
            vec2 g = vec2(d.x * z, z) * 3.0, w = fwidth(g);
            g.y += fract(t * 8.99);
            vec2 l = abs(fract(g) - 0.5) * 2.0;
            vec2 on = smoothstep(vec2(1.0) - w * 2.5 - 0.1, vec2(1.0), l) * clamp(1.4 - 2.0 * w, 0.0, 1.0);
            vec3 ground = vec3(0.58, 0.05, 0.62) + vec3(0.2, 0.02, 0.2) * n.z;
            ground = mix(ground, vec3(0.86, 0.42, 0.88), p_grid * max(on.x, on.y) * (0.6 + 1.4 * p_beat * u_hit));
            ground = mix(ground, vec3(1.0, 0.7, 0.92), crest * crest * 0.85);
            c = mix(sky, ground, exp2(-0.04 * z));
        }
    }
    q = q * 2.0 - 1.0;
    gl_FragColor = vec4(c * (1.0 - 0.3 * dot(q, q)) * p_bright, 1.0);
}
