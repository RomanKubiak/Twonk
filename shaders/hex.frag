// hex.frag - groovecan zero default visual: a row of 8 pointy-top hexagons (the
// core UI's design language), one per sequencer track, each pulsing to its OSC
// trigger envelope, with a global beat flash. Reacts to the uniforms the RPi3B
// streams over OSC; animates on its own (idle shimmer) when nothing is connected.
// The @param uniforms are knobs/modulation targets on the 3B's VIDEO tab.
precision mediump float;

uniform vec2  u_resolution;
uniform float u_time;
uniform float u_hit;                       // global trigger (any track)
uniform float u_trk0, u_trk1, u_trk2, u_trk3, u_trk4, u_trk5, u_trk6, u_trk7;

uniform float p_size;    // @param 0.5 2.5 1.0 Size
uniform float p_pulse;   // @param 0.0 2.0 1.0 Pulse
uniform float p_hue;     // @param 0.0 1.0 0.0 Hue
uniform float p_glow;    // @param 0.0 1.0 0.08 Glow
uniform float p_shimmer; // @param 0.0 6.0 1.5 Shimmer
uniform float p_spread;  // @param 0.0 0.4 0.0 Spread

void main() {
    vec2 uv = (gl_FragCoord.xy - 0.5 * u_resolution) / u_resolution.y;
    float aspect = u_resolution.x / u_resolution.y;

    float trk[8];
    trk[0] = u_trk0; trk[1] = u_trk1; trk[2] = u_trk2; trk[3] = u_trk3;
    trk[4] = u_trk4; trk[5] = u_trk5; trk[6] = u_trk6; trk[7] = u_trk7;

    vec3 col = vec3(0.02, 0.03, 0.06);
    float r = 0.055 * p_size;

    // hue rotation of the two tint colours (cheap: rotate around the grey axis)
    float ha = p_hue * 6.2831853;
    vec3 k = vec3(0.57735);
    float ch = cos(ha), sh = sin(ha);
    vec3 cold = vec3(0.10, 0.80, 0.95);
    vec3 hot  = vec3(1.00, 0.25, 0.70);
    cold = cold * ch + cross(k, cold) * sh + k * dot(k, cold) * (1.0 - ch);
    hot  = hot  * ch + cross(k, hot)  * sh + k * dot(k, hot)  * (1.0 - ch);

    for (int i = 0; i < 8; i++) {
        float fx = (float(i) + 0.5) / 8.0;               // 0..1 across the screen
        float wave = sin(u_time * 0.7 + float(i) * 1.3) * p_spread;
        vec2 p = uv - vec2((fx - 0.5) * aspect, wave);

        // pointy-top hexagon distance (flat-top machinery on swapped axes)
        vec2 ap = abs(p.yx);
        float d = max(ap.x * 0.8660254 + ap.y * 0.5, ap.y);

        float idle = 0.06 + 0.05 * sin(u_time * p_shimmer + float(i) * 0.8);
        float e = max(max(trk[i], u_hit * 0.5) * p_pulse, idle);

        float rim = smoothstep(0.004, 0.0, abs(d - r * (0.8 + 0.2 * e)));
        float fill = smoothstep(r, 0.0, d) * e;
        vec3 tint = mix(cold, hot, clamp(e, 0.0, 1.0));
        col += tint * (fill * 1.2 + rim * (0.4 + e));
    }

    col += cold * u_hit * p_glow;                         // beat bloom
    col *= 1.0 - 0.40 * dot(uv, uv);                      // vignette for the CRT corners
    gl_FragColor = vec4(col, 1.0);
}
