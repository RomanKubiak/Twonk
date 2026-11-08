// rgbaxes.frag - Shadertoy "M3BXzm" (3 tumbling RGB axis lines) ported for the
// groovecan zero: GLSL ES, no audio texture - the colour is driven by the OSC beat
// envelope u_hit from the RPi3B instead of iChannel0.
precision mediump float;

uniform vec2  u_resolution;
uniform float u_time;
uniform float u_hit;

uniform float p_speed;   // @param 0.0 8.0 1.0 Speed
uniform float p_zoom;    // @param 0.5 3.0 1.0 Zoom
uniform float p_tint;    // @param 0.0 1.0 0.0 Tint
uniform float p_bright;  // @param 0.0 3.0 1.0 Bright
uniform float p_kick;    // @param 0.0 4.0 1.5 Kick

float DrawLine(vec2 p, mat2 v, mat2 h, vec3 A, vec3 B) {
    A.zy *= v; A.zx *= h;
    B.zy *= v; B.zx *= h;
    vec2 a = A.xy;
    vec2 b = B.xy - a;
    p -= a;
    float hx = clamp(dot(p, b) / dot(b, b), 0.0, 1.0);
    return length(p - b * hx) + 0.01 * mix(A.z, B.z, hx);
}

void main() {
    vec2 R = u_resolution.xy;
    vec2 u = (gl_FragCoord.xy + gl_FragCoord.xy - R) / R.y * 2.0 / p_zoom;

    float t = u_time * p_speed / 60.0;
    vec2 m = vec2(sin(t * 6.2832) * 2.0, sin(t * 6.2832 * 2.0));
    float cy = m.y * 3.1416, cx = m.x * 3.1416;
    mat2 v = mat2(cos(cy), sin(cy), -sin(cy), cos(cy));
    mat2 h = mat2(cos(cx), sin(cx), -sin(cx), cos(cx));

    // beat-reactive RGB weight (was cos(audio)^2); idle breathing keeps it alive
    float x = u_hit + 0.15 + 0.1 * sin(u_time);
    float a = cos(x * 8.9);
    vec3 k = 0.9 * a * a * mix(vec3(0.15, 0.25, 0.55), vec3(0.55, 0.20, 0.12), p_tint);

    vec3 c = vec3(0.0);
    c += k / abs(DrawLine(u, v, h, vec3(0.0), vec3(1.0, 0.0, 0.0)) + 0.01);
    c += k / abs(DrawLine(u, v, h, vec3(0.0), vec3(0.0, 1.0, 0.0)) + 0.01);
    c += k / abs(DrawLine(u, v, h, vec3(0.0), vec3(0.0, 0.0, 1.0)) + 0.01);

    c *= 1.0 + u_hit * p_kick;
    gl_FragColor = vec4(0.8 * p_bright * c, 1.0);
}
