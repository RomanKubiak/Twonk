// VAPORWAVE OUTRUN: over a grid between hills, into a setting sun.
// After the Shadertoy original in heavy/vaporwave_outrun.frag, which felt its way over 256 steps; here
// the hills are four sines and are found in 14.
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
uniform float p_hills;   // @param 0.0 1.5 1.0 Hills

vec4 phase;

float hills(float x, float z)
{
    float h = dot(sin(vec4(0.42, -0.33, 0.23, 0.51) * x + vec4(0.1875, 0.25, -0.3125, 0.4375) * z + phase), vec4(0.15, 0.13, 0.12, 0.10));
    return (h + 0.5) * min(x * x * 0.0045, 1.0) * 8.0 * p_hills;
}

void main()
{
    float t = u_time * p_speed;
    vec2 d = (gl_FragCoord.xy * 2.0 - u_resolution) / u_resolution.y / 1.2;   // a step ahead, so much aside and up
    phase = mod(t * vec4(1.5, 2.0, -2.5, 3.5) + vec4(0.0, 2.1, 4.0, 1.0), 6.28319);   // kept small: 16 bits

    vec3 sky = mix(vec3(0.92, 0.2, 0.79), vec3(0.72, 0.16, 0.76), clamp(d.y, 0.0, 1.0));
    float z = 0.0, was = 3.2, before = 0.0, a = 2.6;
    if (d.y < 0.55) {
        for (int i = 0; i < 14; i++) {   // the first step under the ground
            float now = 3.2 + d.y * a - hills(d.x * a, a);
            if (now < 0.0) { z = mix(before, a, was / (was - now)); break; }
            was = now, before = a, a *= 1.225;
        }
        if (z > 0.0) {   // between the two, once more
            float now = 3.2 + d.y * z - hills(d.x * z, z);
            z = clamp(z + now * (a - before) / max(was + 0.3, 0.3) * 0.5, before, a);
        }
    }
    vec3 c;
    if (z > 0.0) {
        vec2 g = vec2(d.x * z, z), w = fwidth(g);
        g.y += fract(t * 7.9976);
        vec2 l = abs(fract(g + 0.5) - 0.5);
        vec2 on = (1.0 - smoothstep(vec2(0.01), vec2(0.03) + w * 1.1, l)) * clamp(1.3 - 1.3 * w, 0.0, 1.0);
        float far = clamp(z * 0.022, 0.0, 1.0);
        vec3 face = mix(vec3(0.44, 0.28, 0.9), vec3(0.64, 0.3, 0.92), far);
        c = mix(face, mix(vec3(0.45, 1.0, 1.0), vec3(0.5, 0.55, 1.0), far) * (1.0 + p_beat * u_hit), max(on.x, on.y));
    } else {
        vec2 s = d - vec2(0.0, 0.035);
        float bar = abs(fract(d.y * 16.0 + t * 0.31831) - 0.5) * 2.0;   // they sink and grow thicker
        float open = step(0.05, d.y) + step(clamp(0.05 - d.y, 0.0, 0.2) * 5.0, bar);
        float disc = smoothstep(0.292, 0.284, length(s)) * min(open, 1.0);
        c = mix(sky, vec3(1.0, 2.3 * abs(d.y) * (1.0 + p_beat * u_hit), 0.0), disc);
        c += vec3(0.25, 0.05, 0.0) * p_beat * u_hit * smoothstep(0.9, 0.29, length(s));
    }
    gl_FragColor = vec4(c * p_bright, 1.0);
}
