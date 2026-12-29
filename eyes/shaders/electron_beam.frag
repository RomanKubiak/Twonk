// ELECTRON BEAM: a dot of light drawn over a neon grid, as on a tired CRT.
// After the Shadertoy original in heavy/electron_beam.frag, whose trail was a hundred dots a pixel;
// here it is ten short lines.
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
uniform float p_trail;   // @param 0.1 2.0 1.0 Trail
uniform float p_split;   // @param 0.0 4.0 1.0 Split

vec2 beam(float t) { return vec2(cos(t) * 125.0, sin(t * 1.25) * 100.0); }

void main()
{
    float t = u_time * p_speed;
    vec2 p = (gl_FragCoord.xy - 0.5 * u_resolution) * (512.0 / u_resolution.x);

    // the grid, 50 apart, red, green and blue each a little off
    float jitter = 0.4 * sin(p.y * 2.3 + t * 30.0 + 3.0 * sin(p.x * 1.9));
    vec3 gx = vec3(p.x) + p_split * vec3(-2.0 * sin(t * 0.25 + p.y * 0.01), 0.0, 2.0 * sin(t * 0.5 + p.y * 0.01)) + jitter;
    vec3 gy = vec3(p.y) + p_split * vec3(-sin(p.x * 0.0133 + t * 0.25), 0.0, cos(p.x * 0.02 + t * 0.25)) + jitter;
    vec3 near = 50.0 * min(abs(fract(gx * 0.02 + 0.5) - 0.5), abs(fract(gy * 0.02 + 0.5) - 0.5));
    float power = 1.0 + 0.5 * abs(fract(p.y * 0.02 + t * 0.15915) - 0.5);
    vec3 lines = min(vec3(1.0), 0.56 / (near * near + 0.01)) * power * vec3(0.67, 0.01, 0.246);

    // the beam, and where it was
    float glow = 0.0, back = p_trail * 0.1;
    vec2 a = beam(t);
    for (int i = 0; i < 10; i++) {
        float age = float(i) * 0.1;
        vec2 b = beam(t - float(i + 1) * back), e = b - a, v = p - a;
        float h = clamp(dot(v, e) / max(dot(e, e), 0.01), 0.0, 1.0), left = 1.0 - age - 0.1 * h;
        glow = max(glow, left * left / (length(v - e * h) + 0.4));
        a = b;
    }
    glow *= 2.6 * (1.0 + 2.0 * p_beat * u_hit);
    vec3 c = pow(lines, vec3(0.42)) + pow(vec3(glow * 0.25, glow, glow), vec3(0.6)) * (0.6 + 0.4 * glow);
    gl_FragColor = vec4(c * p_bright, 1.0);
}
