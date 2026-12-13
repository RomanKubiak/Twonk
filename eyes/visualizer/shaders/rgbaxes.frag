// rgbaxes.frag - Shadertoy "M3BXzm" ported to glslViewer (audio-reactive).
//
// Three glowing RGB axis lines (X/Y/Z) tumbling in 3D, their colour driven by the
// audio texture. Original by its Shadertoy author; this is a mechanical port:
//   iResolution -> u_resolution   iTime -> u_time   iChannel0 -> u_tex0 (--audio)
//   texture()   -> texture2D()    mainImage() -> main()/gl_FragColor
//   iMouse interaction dropped (headless CRT has no pointer) -> always auto-rotates.
//
// GLES2-safe: explicit mat2 rotations (no mat2(vec4) constructor), texture2D, mediump.

#ifdef GL_ES
precision mediump float;
#endif

uniform vec2  u_resolution;
uniform float u_time;
uniform sampler2D u_tex0;   // --audio capture device
uniform float u_hit;        // optional OSC beat envelope from the 3B (0 when unconnected)

// distance from point p to the projected 3D segment A->B (rotated by pitch v, yaw h)
float DrawLine(vec2 p, mat2 v, mat2 h, vec3 A, vec3 B) {
    A.zy *= v; A.zx *= h;   // rotate endpoint A
    B.zy *= v; B.zx *= h;   // rotate endpoint B
    vec2 a = A.xy;
    vec2 b = B.xy - a;
    p -= a;
    float hx = clamp(dot(p, b) / dot(b, b), 0.0, 1.0);
    return length(p - b * hx) + 0.01 * mix(A.z, B.z, hx);
}

void main() {
    vec2 R = u_resolution.xy;
    vec2 u = (gl_FragCoord.xy + gl_FragCoord.xy - R) / R.y * 2.0;

    float t = u_time / 60.0;

    // Audio tint. Original sampled iChannel0 at raw pixel coords (relying on wrap);
    // here we normalise so screen-x sweeps the spectrum - cleaner on low-res composite.
    vec4 tx = texture2D(u_tex0, gl_FragCoord.xy / R);

    // auto-rotate (replaces the iMouse drag)
    vec2 m = vec2(sin(t * 6.2832) * 2.0, sin(t * 6.2832 * 2.0));

    float cy = m.y * 3.1416, cx = m.x * 3.1416;
    mat2 v = mat2(cos(cy), sin(cy), -sin(cy), cos(cy)); // pitch
    mat2 h = mat2(cos(cx), sin(cx), -sin(cx), cos(cx)); // yaw

    vec3 c = vec3(0.0);
    float a = cos(tx.x * 8.9);
    vec3 k = 0.9 * a * a * vec3(0.15, 0.25, 0.55);      // audio-reactive RGB weight

    c += k / abs(DrawLine(u, v, h, vec3(0.0), vec3(1.0, 0.0, 0.0)) + 0.01);
    c += k / abs(DrawLine(u, v, h, vec3(0.0), vec3(0.0, 1.0, 0.0)) + 0.01);
    c += k / abs(DrawLine(u, v, h, vec3(0.0), vec3(0.0, 0.0, 1.0)) + 0.01);

    c *= 1.0 + u_hit * 1.5;   // OSC beat punches the axes brighter
    gl_FragColor = vec4(0.8 * c, 1.0);
}
