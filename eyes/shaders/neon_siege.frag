// NEON SIEGE: the brain's game, played on the C2's touch screen (eyes/c2/src/game.cpp).
// @game  - zeroapp runs the game over this shader while it is chosen
// This is only the sky behind it: night to violet at the horizon, a haze that swells with the
// beat. The game draws everything else (the stars too) over it, and the post effects take the lot.
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif

uniform vec2  u_resolution;
uniform float u_time;
uniform float u_hit;     // any track's trigger, from the 3B

uniform float p_haze;    // @param 0.0 1.0 0.6 Haze
uniform float p_beat;    // @param 0.0 1.0 0.4 Beat

void main() {
    vec2 uv = gl_FragCoord.xy / u_resolution;            // y up: the ground near the bottom
    vec3 night = vec3(0.02, 0.016, 0.05);
    vec3 violet = vec3(0.24, 0.06, 0.32);
    float h = smoothstep(0.75, 0.04, uv.y);              // towards the horizon
    float pulse = 1.0 + p_beat * u_hit * 1.5;
    float sway = 0.5 + 0.5 * sin(u_time * 0.5 + uv.x * 3.0);
    vec3 c = night + violet * h * h * p_haze * pulse * (0.8 + 0.2 * sway);
    gl_FragColor = vec4(c, 1.0);
}
