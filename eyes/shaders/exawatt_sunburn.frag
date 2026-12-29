// EXAWATT SUNBURN: two ships low over a desert under three suns, one with a laser.
// After the Shadertoy original in heavy/exawatt_sunburn.frag, CC BY-NC-SA 3.0 as it is: give credit, sell
// nothing with it. There a hundred stars were added up for every pixel; here each looks at its own.
// A hit fires the laser (BEAT).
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
uniform float p_beat;    // @param 0.0 1.0 1.0 Beat
uniform float p_roll;    // @param 0.0 1.0 0.5 Roll
uniform float p_stars;   // @param 0.0 1.0 0.5 Stars

float hash(vec2 i) { return fract(sin(dot(i, vec2(2.7, 4.1))) * 43.7); }
float noise(vec2 p)   // comes round every 16
{
    vec2 i = floor(p), f = p - i;
    f = f * f * (3.0 - 2.0 * f);
    vec4 r = fract(sin(vec4(0.0, 2.7, 0.0, 2.7) + vec4(0.0, 0.0, 1.0, 1.0) * 4.1 + mod(i.x, 16.0) * 2.7 + mod(vec4(i.y, i.y, i.y + 1.0, i.y + 1.0), 16.0) * 4.1 - vec4(0.0, 0.0, 1.0, 1.0) * 4.1) * 43.7);
    return mix(mix(r.x, r.y, f.x), mix(r.z, r.w, f.x), f.y);
}
mat2 turn(float a) { float c = cos(a), s = sin(a); return mat2(c, s, -s, c); }
float side(vec2 p, vec2 a, vec2 b) { vec2 e = b - a; return ((p.x - a.x) * e.y - (p.y - a.y) * e.x) * inversesqrt(dot(e, e)); }
float tri(vec2 p, vec2 a, vec2 b, vec2 c) { return max(side(p, a, b), max(side(p, b, c), side(p, c, a))); }   // corners against the clock
float spark(vec2 p, float r) { p = abs(p); return r / (p.x + p.y + 0.002); }

void main()
{
    float t = u_time * p_speed;
    vec2 p = vec2((gl_FragCoord.x - 0.5 * u_resolution.x), gl_FragCoord.y) / u_resolution.y;
    p = p * (0.85 + 0.12 * sin(t * 0.25));
    vec2 q = turn(p_roll * (0.3 * sin(t * 0.25) + 0.12 * sin(t * 0.5 + 1.0))) * (p - vec2(0.0, 0.4)) + vec2(0.0, 0.4);
    float h = q.y - 0.4, fire = clamp(p_beat * u_hit * 2.0, 0.0, 1.0);

    vec3 c;
    if (h > 0.0) {
        // streaks of cloud, stars, three suns, a planet, the far hills
        c = vec3(0.42, 0.3, 0.33) * noise(vec2(q.x / (h + 0.04) * 1.3 + 8.0, 1.0)) * smoothstep(0.5, 0.0, h) + vec3(0.12, 0.08, 0.12);
        vec2 cell = floor(q * 14.0);
        float star = hash(cell);
        c += smoothstep(1.0 - 0.3 * p_stars, 1.0, star) * smoothstep(0.1, 0.0, length(fract(q * 14.0) - 0.5 + 0.7 * (fract(star * 9.0) - 0.5)));
        float sun = length(q - vec2(0.0, 0.5));
        c = mix(c, vec3(1.0, 0.9, 0.55), smoothstep(0.0, 0.09, 0.2 + 0.0025 * sin(100.0 * q.y + 2.0 * t) - sun));
        c += vec3(0.35, 0.14, 0.05) * exp2(-7.0 * max(sun - 0.17, 0.0));
        c += vec3(0.12, 0.2, 0.9) * spark(q - vec2(-0.5, 0.55), 0.075) + vec3(0.5, 0.45, 0.2) * spark(q - vec2(0.15, 0.75), 0.03);
        vec2 g = q - vec2(0.7, 0.6);
        float globe = 0.25 - length(g), night = 0.25 - length(g - vec2(0.022, -0.012));
        c = mix(c, vec3(0.3, 0.32, 0.34) * (0.6 + 0.6 * noise(vec2(3.0, g.y * 22.0 + g.x * 9.0))), 0.45 * smoothstep(0.0, 0.006, globe) * smoothstep(0.03, -0.03, night));
        c = mix(c, vec3(0.4, 0.16, 0.18), smoothstep(0.004, 0.0, h - 0.045 * noise(vec2(q.x * 9.0 + 8.0, 4.0))));
    } else {
        float far = min(0.1 / (0.004 - h), 25.0), clear_ = smoothstep(6.0, 0.8, far);   // no ripples where they are finer than the dots
        vec2 g = vec2(q.x * far * 9.0 + 8.0, far * 3.0 + t * 5.09296);
        float sand = mix(0.45, noise(g) * 0.65 + 0.35 * noise(g * vec2(2.0, 1.0) + 5.0), clear_);
        c = vec3(0.66, 0.24, 0.22) * (0.25 + 1.1 * sand * sand);
    }
    c += vec3(0.3, 0.36, 0.36) * smoothstep(0.35, 0.0, abs(h));   // the haze

    // the one that flees, small, near the horizon
    vec2 a = turn(1.2 * sin(t * 0.5) * sin(t * 0.75 + 1.0)) * (q - vec2(0.22 * sin(t * 0.25) , 0.44 + 0.03 * sin(t)));
    vec2 prey = a;
    a.x = abs(a.x);
    float hull = min(tri(a, vec2(0.0), vec2(0.0, -0.007), vec2(0.03, -0.018)), tri(a, vec2(0.0, 0.026), vec2(0.0, 0.0), vec2(0.003, 0.0)));
    c = mix(c, vec3(0.03, 0.02, 0.03), smoothstep(0.002, 0.0, hull));
    c += vec3(0.99, 0.3, 0.1) * spark(a, 0.005);
    c = mix(c, vec3(0.5, 0.9, 1.0), fire * 0.7 * smoothstep(0.02, 0.0, abs(length(prey) - 0.05)));   // its shield

    // the one that hunts, white, from behind
    vec2 b = turn(0.9 * sin(t * 0.25) + 0.5 * sin(t)) * (q - vec2(0.1 * sin(t * 0.5), 0.15)) * 0.75;
    b.x = abs(b.x);
    float flap = 0.015 * (1.0 + sin(t * 0.75));
    c += vec3(0.9, 0.75, 0.7) * smoothstep(0.0, 0.03, 0.5 * b.x * b.x) * smoothstep(0.1, 0.0, abs(b.y + 10.0 * b.x * b.x + 0.1)) * noise(vec2(b.x * 40.0, b.y * 14.0 + t * 10.1859));
    float body = min(tri(b, vec2(0.0), vec2(0.0, -0.06), vec2(0.05, -0.05)), min(tri(b, vec2(0.0, -0.03), vec2(0.0, -0.04), vec2(0.08, -0.03 - flap)), tri(b, vec2(0.0, -0.005), vec2(0.0, -0.012), vec2(0.03, -0.01))));
    c = mix(c, vec3(0.95, 0.9, 0.9), smoothstep(0.003, 0.0, body));
    c = mix(c, vec3(0.1, 0.05, 0.06), smoothstep(0.004, 0.0, tri(b, vec2(0.0, -0.041), vec2(0.0, -0.059), vec2(0.049, -0.05))));
    c += vec3(0.99, 0.3, 0.1) * spark(b - vec2(0.02, -0.05), 0.012);
    c += fire * vec3(1.0, 0.5, 0.45) * smoothstep(0.004, 0.0, abs(b.x - 0.005)) * step(0.0, b.y) * smoothstep(0.5, 0.3, b.y);
    c += fire * vec3(0.2, 0.06, 0.05);
    gl_FragColor = vec4(c * p_bright, 1.0);
}
