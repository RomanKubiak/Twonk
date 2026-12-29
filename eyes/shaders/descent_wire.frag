// descent_wire: a wireframe take on descent_3d.frag (Shadertoy), light enough for the C2's Mali-450.
// The same camera gliding down over a city of towers, but each block is one tower (not five plus a
// sign), the ray crosses at most 12 blocks, and the towers are drawn as neon
// edges instead of lit windows, signs and street lights.
// The city repeats every 8 blocks and the camera crosses exactly 16 x 8 of them while u_time runs
// once round its 8 pi wrap, so the flight never jumps.
#extension GL_OES_standard_derivatives : enable
precision mediump float;

uniform vec2  u_resolution;
uniform float u_time;
uniform float u_hit;     // any track's trigger, from the 3B

uniform float p_speed;   // @param 0.0 4.0 1.0 Speed
uniform float p_bright;  // @param 0.0 2.0 1.0 Bright
uniform float p_beat;    // @param 0.0 1.0 0.0 Beat
uniform float p_fill;    // @param 0.0 1.0 0.1 Fill

const vec3 cameraDir = vec3(-2.0, -1.0, -2.0) / 3.0;   // normalized
const float cameraDist = 9.0;
const float zoom = 3.5;
const float period = 8.0;                              // blocks before the city repeats
const float flight = 3.0 / 3.14159265;                 // 16 x 8 blocks per 8 pi s
const vec3 fogColor = vec3(0.25, 0.0, 0.3);
const vec3 lineA = vec3(0.0, 0.3, 1.5);
const vec3 lineB = vec3(0.5, 1.5, 2.0);

// Hashes that stay small: the Mali-450 computes in 16-bit floats (largest 65504, 11 bits), where
// the usual fract(big product) hashes overflow or come out the same for every block. Blocks
// repeat every 8, so a Weyl step over the block's place in the 8 x 8 tile, squared up once, does.
float hash1(vec2 p) {
    float h = fract(dot(mod(p, period), vec2(0.7548777, 0.5698403)) + 0.1);
    return fract(h * h * 13.17 + h * 5.31);
}

vec2 hash2(vec2 p) {
    return vec2(hash1(p), hash1(p + vec2(3.0, 5.0)));
}

// x: distance along the ray, y: how far the hit is from the nearest edge of its face,
// z: face (-1/1 sides, 0 top), w: the block's id (-1: nothing hit)
vec4 castRay(vec3 eye, vec3 ray, vec2 center) {
    vec2 block = floor(eye.xy);
    vec3 ri = 1.0 / ray;
    vec3 rs = sign(ray);
    vec3 side = 0.5 + 0.5 * rs;
    vec2 ris = ri.xy * rs.xy;
    vec2 dis = (block - eye.xy + 0.5 + rs.xy * 0.5) * ri.xy;

    for (int i = 0; i < 12; ++i) {
        float d = dot(block - center, cameraDir.xy);
        float height = 3.0 * hash1(block) - 1.0 + 1.5 * d - 0.1 * d * d;
        vec2 jitter = hash2(block);
        vec3 lo = vec3(block + 0.45 * jitter, -100.0);
        vec3 hi = vec3(block + 0.55 + 0.45 * jitter.yx, height);

        vec3 wall = mix(hi, lo, side);
        vec3 t = (wall - eye) * ri;
        vec3 dim = step(t.zxy, t) * step(t.yzx, t);
        float maxT = dot(dim, t);
        vec3 p = eye + maxT * ray;
        vec3 normal = dim;
        dim += step(lo, p) * step(p, hi);
        if (dim.x * dim.y * dim.z > 0.5) {
            vec3 q = min(p - lo, hi - p) + 100.0 * normal;   // along the face only
            return vec4(maxT, min(min(q.x, q.y), q.z), normal.x - normal.y, hash1(block + vec2(1.0, 6.0)));
        }

        vec2 next = step(dis.xy, dis.yx);
        dis += next * ris;
        block += next * rs.xy;
    }
    return vec4(100.0, 0.0, 0.0, -1.0);
}

void main() {
    float time = u_time * p_speed;
    vec2 center = -flight * time * cameraDir.xy;
    vec3 eye = vec3(center, 0.0) - cameraDist * cameraDir;

    vec3 right = normalize(cross(cameraDir, vec3(0.0, 0.0, 1.0)));
    vec3 up = cross(right, cameraDir);
    // in screen heights, not pixels: squaring hundreds of pixels in normalize() overflows 16 bits
    vec2 xy = (2.0 * gl_FragCoord.xy - u_resolution) / u_resolution.y;
    vec3 ray = normalize(xy.x * right + xy.y * up + zoom * cameraDir);

    vec4 res = castRay(eye, ray, center);
    vec3 color = fogColor * 0.4;
    if (res.w >= 0.0) {
        float edge = 1.0 - smoothstep(0.0, 1.5 * fwidth(res.y), res.y);
        vec3 line = mix(lineA, lineB, res.w);
        color = line * (edge + p_fill * (0.6 + 0.4 * abs(res.z)));   // the roofs a little darker
        float fog = exp(-0.7 * max(res.x - 7.0, 0.0));
        color = mix(fogColor * 0.4, color, fog);
    }
    gl_FragColor = vec4(color * p_bright * (1.0 + p_beat * u_hit), 1.0);
}
