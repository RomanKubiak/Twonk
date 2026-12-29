// fairy_wire: a wireframe take on shaderdough_fairy.frag (Shadertoy), light enough for the C2's
// Mali-450. The original marches 100 steps through a twisted, inflated icosahedron and glows where
// the ray grazes its surface. Here the surface is the sphere it inflates to, hit exactly (front and
// back), and the twisted faces are worked out at those two points only: each face edge is a neon
// line (from screen-space derivatives), the back one dimmer, with a glow towards the rim.
// One turn of the three-fold pattern takes 2 pi / 3 s, and the colours cycle 12 times per 8 pi s,
// so both carry on unbroken when u_time wraps.
#extension GL_OES_standard_derivatives : enable
precision mediump float;

uniform vec2  u_resolution;
uniform float u_time;
uniform float u_hit;     // any track's trigger, from the 3B

uniform float p_speed;   // @param 0.0 4.0 1.0 Speed
uniform float p_bright;  // @param 0.0 2.0 1.0 Bright
uniform float p_beat;    // @param 0.0 1.0 0.0 Beat
uniform float p_twist;   // @param 0.0 20.0 10.5 Twist
uniform float p_fill;    // @param 0.0 1.0 0.15 Fill

#define PI 3.14159265359
#define PHI 1.618033988749895

const float radius = 0.9;

mat3 rotationMatrix(vec3 axis, float angle) {
    axis = normalize(axis);
    float s = sin(angle), c = cos(angle), oc = 1.0 - c;
    return mat3(oc * axis.x * axis.x + c,          oc * axis.x * axis.y - axis.z * s, oc * axis.z * axis.x + axis.y * s,
                oc * axis.x * axis.y + axis.z * s, oc * axis.y * axis.y + c,          oc * axis.y * axis.z - axis.x * s,
                oc * axis.z * axis.x - axis.y * s, oc * axis.y * axis.z + axis.x * s, oc * axis.z * axis.z + c);
}

void pR(inout vec2 p, float a) { p = cos(a) * p + sin(a) * vec2(p.y, -p.x); }

vec3 nc;
void pReflect(inout vec3 p, vec3 n) {
    float t = dot(p, n);
    if (t < 0.0) p -= 2.0 * t * n;
}
void pModIcosahedron(inout vec3 p) {
    p = abs(p);
    pReflect(p, nc);
    p.xy = abs(p.xy);
    pReflect(p, nc);
    p.xy = abs(p.xy);
    pReflect(p, nc);
}

void pModPolar3(inout vec2 p) {
    float angle = 2.0 * PI / 3.0;
    float a = mod(atan(p.y, p.x) + angle / 2.0, angle) - angle / 2.0;
    p = vec2(cos(a), sin(a)) * length(p);
}

float splitPlane(float a, float b, vec3 p, vec3 plane) { return mix(a, b, max(sign(dot(p, plane)), 0.0)); }

float icosahedronIndex(vec3 p) {
    vec3 sp = sign(p);
    vec3 s = sp * 0.5 + 0.5;
    vec3 plane = vec3(-1.0 - PHI, -1.0, PHI);
    float idx = s.x + s.y * 2.0 + s.z * 4.0;
    idx = splitPlane(idx, 8.0 + s.y + s.z * 2.0, p, plane * sp);
    idx = splitPlane(idx, 12.0 + s.x + s.y * 2.0, p, plane.yzx * sp);
    idx = splitPlane(idx, 16.0 + s.z + s.x * 2.0, p, plane.zxy * sp);
    return idx;
}

vec3 icosahedronVertex(vec3 p) {
    vec3 v = vec3(PHI, 1.0, 0.0);
    vec3 sp = sign(p);
    vec3 v1 = v.xyz * sp, v2 = v.yzx * sp, v3 = v.zxy * sp;
    vec3 plane = vec3(1.0, PHI, -PHI - 1.0);
    float split = max(sign(dot(p, plane.xyz * sp)), 0.0);
    vec3 result = mix(v2, v1, split);
    plane = mix(plane.yzx * -sp, plane.zxy * sp, split);
    split = max(sign(dot(p, plane)), 0.0);
    return normalize(mix(result, v3, split));
}

// how far p is from its nearest vertex, 0 at the vertex to 1 at the face's far side
vec4 icosahedronAxisDistance(vec3 p) {
    vec3 iv = icosahedronVertex(p);
    vec3 originalIv = iv;
    vec3 pn = normalize(p);
    pModIcosahedron(pn);
    pModIcosahedron(iv);
    float boundryDist = pn.x / iv.x;
    float roundDist = 1.0 - length(iv - pn) / length(iv - vec3(0.0, 0.0, 1.0));
    float blend = pow(1.0 - boundryDist, 6.0);
    return vec4(originalIv, mix(roundDist, boundryDist, blend));
}

// The face a point of the sphere falls in, after the spin and the twist (x), and how far it is from
// the nearest of the planes that split the faces (y): continuous, so its derivative draws unbroken
// lines, where the index's own jumps fall between the 2 x 2 pixel blocks half the time.
vec2 faceAt(vec3 p, float spin) {
    float a = atan(1.0, PHI + 1.0);
    pR(p.yz, a);
    pR(p.yx, spin);
    pR(p.yz, a);
    vec3 twistCenter = vec3(0.7, 0.0, 0.0);
    pR(twistCenter.yx, spin);
    pR(twistCenter.yz, a);
    p += twistCenter;
    vec4 axis = icosahedronAxisDistance(p);
    p *= rotationMatrix(axis.xyz, axis.w * p_twist);
    p -= twistCenter;
    pR(p.yz, -a);
    pR(p.xy, -PI / 2.0);
    pModPolar3(p.xy);
    pR(p.xy, -PI / 2.0);
    pR(p.yz, -a);
    float idx = icosahedronIndex(p);
    vec3 sp = sign(p);
    vec3 plane = vec3(-1.0 - PHI, -1.0, PHI) * sp;
    vec3 q = abs(p);
    float d = min(min(q.x, q.y), q.z);
    d = min(d, min(abs(dot(p, plane)), min(abs(dot(p, plane.yzx)), abs(dot(p, plane.zxy)))) / (2.0 * PHI));
    return vec2(idx == 3.0 ? 2.0 : idx, d);
}

vec3 spectrum(float n) { return 0.5 + 0.5 * cos(6.28318 * (n + vec3(0.0, 0.33, 0.67))); }

// one side of the shell: the edges of its faces, a faint fill, a glow towards the rim
vec3 shell(vec3 p, float spin, float colours, float rim) {
    vec2 face = faceAt(p, spin);
    float edge = 1.0 - smoothstep(0.0, 1.5 * fwidth(face.y), face.y);
    vec3 c = spectrum(fract(face.x / 10.0 + colours));
    return c * (edge + p_fill + 0.6 * pow(rim, 4.0));
}

void main() {
    float cospin = cos(PI / 5.0);
    nc = vec3(-0.5, -cospin, sqrt(0.75 - cospin * cospin));

    float time = u_time * p_speed;
    float spin = time + PI / 6.0;
    float colours = time * 12.0 / (8.0 * PI);

    vec2 uv = (2.0 * gl_FragCoord.xy - u_resolution) / u_resolution.y;
    vec3 ro = vec3(-1.5, 1.6, 0.0);
    vec3 ww = normalize(-2.0 * ro + vec3(0.0, 0.1, 0.0));
    vec3 uu = normalize(cross(ww, vec3(0.0, 1.0, 0.0)));
    vec3 vv = normalize(cross(uu, ww));
    vec3 rd = normalize(mat3(uu, vv, ww) * vec3(uv, 1.6));   // a longer lens than the original 1.0: fills the screen more

    vec3 color = vec3(0.023, 0.0, 0.03);
    float b = dot(ro, rd);
    float h = b * b - dot(ro, ro) + radius * radius;
    if (h > 0.0) {
        h = sqrt(h);
        float rim = 1.0 - h / radius;   // 0 facing the camera, 1 at the silhouette
        color += 0.45 * shell(ro + (-b + h) * rd, spin, colours, rim);   // the back, through the front
        color += shell(ro + (-b - h) * rd, spin, colours, rim);
    }
    gl_FragColor = vec4(color * p_bright * (1.0 + p_beat * u_hit), 1.0);
}
