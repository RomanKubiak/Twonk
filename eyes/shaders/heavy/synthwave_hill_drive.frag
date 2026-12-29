// Converted from Shadertoy for c2app (GLSL ES 1.00) by eyes/shaders/tools/shadertoy2c2.py.
#extension GL_OES_standard_derivatives : enable
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif

uniform vec2  u_resolution;
uniform float u_time;
uniform float u_hit;     // any track's trigger, from the 3B

uniform float p_speed;   // @param 0.0 4.0 1.0 Speed
uniform float p_bright;  // @param 0.0 2.0 1.0 Bright
uniform float p_beat;    // @param 0.0 1.0 0.0 Beat

#define iTime (u_time * p_speed)
#define iResolution vec3(u_resolution, 1.0)
#define iDate vec4(0.0, 0.0, 0.0, iTime)
#define iMouse vec4(0.0)
#define iFrame int(iTime * 60.0)

#define AA 2
#define speed 8.0
#define MAX_STEPS 320
#define MAX_DIST 100.0
#define SURF_DIST 0.001
#define PI 3.14159265
#define GAMMA 2.2
#define EXPOSURE 1.1

// Enhanced color palette for better synthwave feel
vec3 sunColor = vec3(1.0, 0.4, 0.0);
vec3 skyColor1 = vec3(0.5, 0.0, 0.5);  // Deep purple
vec3 skyColor2 = vec3(0.8, 0.0, 0.4);  // Hot pink
vec3 gridColor = vec3(1.0, 0.2, 0.8);   // Neon pink

float hash21(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * vec3(.1031, .1030, .0973));
    p3 += dot(p3, p3.yzx + 19.19);
    return fract((p3.x + p3.y) * p3.z);
}

vec2 rotate2D(vec2 p, float a) {
    float s = sin(a);
    float c = cos(a);
    return vec2(p.x * c - p.y * s, p.x * s + p.y * c);
}

float terrainHeight(vec2 p) {
    float h = 0.0;
    float amp = 0.5;
    float freq = 1.0;
    vec2 shift = vec2(iTime * 0.2, 0.0);
    
    for (int i = 0; i < 5; i++) {
        p = rotate2D(p, 0.5);
        h += sin(p.x * freq + shift.x) * cos(p.y * freq) * amp;
        freq *= 1.8;
        amp *= 0.7;
    }
    
    return h;
}

float gridPattern(vec2 p) {
    p *= 10.0; // Grid scale
    vec2 grid = abs(fract(p - 0.5) - 0.5) / fwidth(p);
    float line = min(grid.x, grid.y);
    return 1.0 - smoothstep(0.0, 1.5, line);
}

vec3 sun(vec3 rd) {
    vec3 sunPos = normalize(vec3(0.0, 0.2 + 0.1 * sin(iTime * 0.2), 1.0));
    float sunDisk = smoothstep(0.03, 0.025, distance(rd, sunPos));
    float sunGlow = exp(-4.0 * distance(rd, sunPos));
    return sunColor * (sunDisk + sunGlow * 0.4);
}

vec3 skybox(vec3 rd) {
    // Improved sky gradient
    float horizon = pow(1.0 - abs(rd.y), 4.0);
    vec3 sky = mix(skyColor1, skyColor2, rd.y * 0.5 + 0.5);
    sky = mix(sky, sunColor * 0.8, horizon * 0.3);
    
    // Add sun
    sky += sun(rd);
    
    // Removed stars noise to reduce high noise artifact
    // float stars = pow(hash21(rd.xy * 100.0), 20.0) * (1.0 - rd.y) * 0.5;
    // sky += vec3(stars);
    
    return sky;
}

vec2 map(vec3 p) {
    float ground = p.y - terrainHeight(p.xz * 0.3);
    float grid = gridPattern(p.xz) * step(p.y, terrainHeight(p.xz * 0.3) + 0.1);
    return vec2(ground, grid);
}

vec3 calcNormal(vec3 p) {
    vec2 e = vec2(0.001, 0.0);
    vec3 n = vec3(
        map(p + e.xyy).x - map(p - e.xyy).x,
        map(p + e.yxy).x - map(p - e.yxy).x,
        map(p + e.yyx).x - map(p - e.yyx).x
    );
    return normalize(n);
}

vec3 tonemap(vec3 color) {
    // ACES-like tonemap
    float a = 2.51;
    float b = 0.03;
    float c = 2.43;
    float d = 0.59;
    float e = 0.14;
    return clamp((color * (a * color + b)) / (color * (c * color + d) + e), 0.0, 1.0);
}

vec4 raymarch(vec3 ro, vec3 rd) {
    float dO = 0.0;
    float glow = 0.0;
    
    for (int i = 0; i < MAX_STEPS; i++) {
        vec3 p = ro + rd * dO;
        vec2 res = map(p);
        
        glow += res.y / (1.0 + dO * dO * 0.1);
        
        if (abs(res.x) < SURF_DIST * dO || dO > MAX_DIST)
            break;
        dO += res.x * 0.5;
    }
    
    return vec4(dO, glow * 0.2, 0.0, 0.0);
}

void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = (fragCoord - 0.5 * iResolution.xy) / iResolution.y;
    vec3 col = vec3(0.0);
    
    for (float x = 0.0; x < 1.0; x += 1.0 / float(AA)) {
        for (float y = 0.0; y < 1.0; y += 1.0 / float(AA)) {
            vec2 offset = vec2(x, y) / float(AA);
            vec2 subuv = uv + offset / iResolution.y;
            
            // Camera setup
            float camHeight = 2.5 + sin(iTime * 0.2) * 0.5;
            vec3 ro = vec3(0.0, camHeight, -3.0 + iTime * speed);
            vec3 lookAt = vec3(0.0, camHeight - 0.5, ro.z + 4.0);
            
            // Camera matrix
            vec3 forward = normalize(lookAt - ro);
            vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), forward));
            vec3 up = cross(forward, right);
            vec3 rd = normalize(forward + right * subuv.x + up * subuv.y);
            
            // Scene rendering
            vec4 rm = raymarch(ro, rd);
            float d = rm.x;
            float glow = rm.y;
            
            if (d < MAX_DIST) {
                vec3 p = ro + rd * d;
                vec3 n = calcNormal(p);
                
                // Material
                vec3 baseColor = mix(vec3(0.1, 0.0, 0.2), gridColor, glow);
                
                // Reflections
                vec3 reflected = reflect(rd, n);
                vec3 reflectedColor = skybox(reflected);
                
                // Fresnel
                float fresnel = pow(1.0 - max(dot(-rd, n), 0.0), 5.0);
                
                // Final surface color
                vec3 surfaceColor = mix(baseColor, reflectedColor, fresnel * 0.7);
                
                // Fog
                float fogAmount = 1.0 - exp(-d * 0.03);
                col += mix(surfaceColor, skybox(rd), fogAmount);
            } else {
                col += skybox(rd);
            }
        }
    }
    
    // Post-processing
    col /= float(AA * AA);
    col *= EXPOSURE;
    col = tonemap(col);
    col = pow(col, vec3(1.0 / GAMMA));
    
    // Subtle vignette
    vec2 vignetteUV = fragCoord / iResolution.xy * 2.0 - 1.0;
    float vignette = 1.0 - dot(vignetteUV, vignetteUV) * 0.3;
    col *= vignette;
    
    fragColor = vec4(col, 1.0);
}

void main()
{
    vec4 color = vec4(0.0, 0.0, 0.0, 1.0);
    mainImage(color, gl_FragCoord.xy);
    gl_FragColor = vec4(color.rgb * p_bright * (1.0 + p_beat * u_hit), 1.0);
}
