// NEON TRIANGULATOR: down a three-sided tunnel, its edges of light, its walls half mirrors.
// After the Shadertoy original in heavy/neon_triangulator.frag (CC0), which marched up to 77 steps for each
// of four reflections. Here a wall is met by a division, and light sits on the walls.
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
uniform float p_mirror;  // @param 0.0 1.0 0.45 Mirrors
uniform float p_hue;     // @param 0.0 1.0 0.0 Hue

float hash(vec2 i) { return fract(sin(dot(i, vec2(2.7, 4.1))) * 43.7); }
vec3 hue(float h) { return clamp(abs(fract(vec3(h) + vec3(1.0, 0.6667, 0.3333)) * 6.0 - 3.0) - 1.0, 0.1, 1.0); }

void main()
{
    float t = u_time * p_speed, along = t * 0.31831, first = floor(along), into = (along - first) * 3.0;   // a ring every 3
    vec2 p = (gl_FragCoord.xy * 2.0 - u_resolution) / u_resolution.y;
    vec2 at = vec2(0.0), d = p;
    float z = into, pass = 1.0;
    vec3 c = vec3(0.0);
    for (int i = 0; i < 3; i++) {
        // the wall it meets first: below, right above, left above, each 0.2357 from the middle
        vec3 go = vec3(-d.y, dot(d, vec2(0.866, 0.5)), dot(d, vec2(-0.866, 0.5)));
        vec3 off = 0.2357 - vec3(-at.y, dot(at, vec2(0.866, 0.5)), dot(at, vec2(-0.866, 0.5)));
        vec3 far = max(off, 0.0) / max(go, 0.004) + 100.0 * (1.0 - step(0.004, go));   // never the one it has just left
        float s = min(far.x, min(far.y, far.z));
        vec2 n = s == far.x ? vec2(0.0, -1.0) : s == far.y ? vec2(0.866, 0.5) : vec2(-0.866, 0.5);
        float wall = s == far.x ? 0.0 : s == far.y ? 1.0 : 2.0;
        at += d * s, z += 2.0 * s;
        float gone = z - into, fade = exp2(-0.22 * gone);
        float side = dot(at, vec2(-n.y, n.x)), edge = max(0.4082 - abs(side), 0.0);
        float ring = abs(fract(z * 0.33333 + 0.5) - 0.5) * 3.0;
        vec3 own = hue(0.7 + p_hue + 0.15 * (3.0 * at.y + at.x));
        float dash = mix(1.0, 2.0 - 4.0 * abs(fract(z * 8.0) - 0.5), fade * fade);
        float soft = 0.0002 + 0.00002 * gone;
        float light = 0.0014 * (1.0 + 2.0 * p_beat * u_hit) / (ring * ring + soft) + 0.00022 * max(dash, 0.0) / (edge * edge + soft);
        float lamp = 0.0556 / (side * side + 0.0556 + ring * ring);
        c += own * pass * (light * fade + 0.05 * lamp * lamp * lamp * fade);
        // a panel that mirrors, or black
        vec2 tile = vec2(side * 6.0 + 9.0, z * 1.6667);
        float r = hash(floor(tile) + vec2(wall * 5.0, mod(first, 8.0) * 5.0));
        float big = hash(floor(tile * 0.5) + vec2(wall * 3.0 + 1.0, mod(first, 8.0) * 2.5));
        pass *= step(1.0 - p_mirror, max(r * 0.85, big)) * 0.45;
        if (pass < 0.05 || gone > 14.0) break;
        d -= 2.0 * dot(d, n) * n;
    }
    c += vec3(0.5, 0.22, 0.9) * 0.004 / (dot(p, p) + 0.0008);
    c = c * (0.6 + 2.0 * c) / (1.0 + 2.0 * c * c + c);
    gl_FragColor = vec4(sqrt(clamp(c, 0.0, 1.0)) * p_bright, 1.0);
}
