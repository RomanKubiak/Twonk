// SYNTHWAVE CANYON: down a canyon of glowing lines towards a banded sun.
// After the Shadertoy original in heavy/synthwave_canyon.frag (CC0): there 24 sheets with noise from 12
// hashes each, here 14 with four sines each.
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
uniform float p_walls;   // @param 0.0 2.0 1.0 Walls
uniform float p_glow;    // @param 0.0 2.0 1.0 Glow

void main()
{
    float t = u_time * p_speed;
    vec2 q = gl_FragCoord.xy / u_resolution, p = (gl_FragCoord.xy * 2.0 - u_resolution) / u_resolution.y;

    // the sky: a sun with bands in its lower part, a line round it, and its glow
    vec2 s = p - vec2(0.0, 0.25);
    float round_ = length(s) - 0.833, band = abs(fract(s.y * 8.0) - 0.5) * 0.125;
    float disc = max(round_, -max(band - 0.021, s.y + 0.0625) - 1.0 * step(-0.0625, s.y));
    vec3 light = mix(vec3(1.0, 1.0, 0.05), vec3(1.0, 0.05, 1.0), clamp((0.85 - s.y) * 0.75, 0.0, 1.0));
    float low = smoothstep(-1.05, 0.0, s.y);
    vec3 glow = mix(vec3(0.6, 0.7, 1.0), sqrt(light), low);
    vec3 sky = vec3(0.125, 0.0, 0.125) + 0.65 * glow * exp2(-3.6 * max(disc, 0.0)) * low;
    sky = mix(sky, light * low, smoothstep(0.007, -0.007, disc));
    sky = mix(sky, glow * 1.5, smoothstep(0.009, 0.0, abs(round_)));

    // the sheets, the nearest first, twelve of them in 8 pi seconds
    float along = t * 0.477465, into = fract(along), first = floor(along);
    vec2 sway = 0.1 * vec2(cos(t * 0.25), sin(t * 0.5));
    vec3 c = vec3(0.0);
    float clear_ = 1.0;
    for (int i = 1; i <= 14; i++) {
        float ahead = (float(i) - into) * 0.5, n = mod(first + float(i), 12.0), turn = n * 0.5236;
        vec2 at = p * (0.5 * ahead) + sway - 0.2 * vec2(cos(turn), sin(turn + turn));
        if (at.y > 1.1 || clear_ < 0.06) break;
        float rough = 0.7 + dot(sin(at.x * vec4(2.1, -3.7, 5.3, 1.2) + turn * vec4(1.0, 2.0, 3.0, -1.0)), vec4(0.2, 0.13, 0.09, 0.2));
        float h = p_walls * rough * smoothstep(0.0, 1.25, abs(at.x)) - 0.35;
        float d = at.y - h, w = 0.005 * ahead;
        float line = smoothstep(w, -w, abs(d) - w) + p_glow * exp2(-130.0 * abs(d)) * (1.0 + 2.0 * p_beat * u_hit);
        float hue = sin(turn);
        vec3 tint = vec3(0.68 + 0.3 * hue, 0.62 - 0.14 * hue, 1.0);
        vec3 own = tint * max(line + (h * h - at.y - 0.125) * 0.5, 0.0);
        float cover = min(smoothstep(w, -w, d) + line, 1.0) * smoothstep(0.0, 0.05, ahead);
        own = mix(sky, min(own, 1.0), smoothstep(7.0, 5.5, ahead));
        c += own * cover * clear_;
        clear_ *= 1.0 - cover;
    }
    c = sqrt(clamp(c + sky * clear_, 0.0, 1.0));
    c = c * 0.6 + 0.4 * c * c * (3.0 - 2.0 * c);
    c = mix(c, vec3(dot(c, vec3(0.33))), -0.4);
    c *= 0.5 + 0.5 * sqrt(clamp(19.0 * q.x * q.y * (1.0 - q.x) * (1.0 - q.y), 0.0, 1.0));
    gl_FragColor = vec4(c * p_bright, 1.0);
}
