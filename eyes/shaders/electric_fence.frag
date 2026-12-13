// Converted from Shadertoy for zeroapp (GLSL ES 1.00) by eyes/shaders/tools/shadertoy2zero.py.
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

const float PI = 3.141593;
const float TWO_PI = PI * 2.0;

float rand(float v) {
    return fract(sin(v) * 5364.54367);
}

float noise(float v){
    float i = floor(v);
    float f = fract(v);   
    float a = rand(i);
    float b = rand(i + 1.0);                   
    return mix(a, b, smoothstep(0.0, 1.0, f));
}

vec2 rotate2D(float angle, vec2 uv) {
    return mat2(cos(angle), -sin(angle), sin(angle), cos(angle)) * uv;
}

float hex(vec2 p, float thickness) {
    p.x *= 0.57735 * 2.0;
	p.y += mod(floor(p.x), 2.0) * 0.5;
	p = abs((mod(p, 1.0) - 0.5));
    float sm = thickness * 0.5;
	return smoothstep(thickness + sm, thickness - sm, abs(max(p.x * 1.5 + p.y, p.y * 2.0) - 1.0));
}

vec3 pallete() {
    vec3 ORANGE = vec3(0.7, 0.3, 0.1);
	vec3 BROWN = vec3(0.5, 0.35, 0.2);
    vec3 PURPLE = vec3(0.6, 0.2, 0.5);
    vec3 RED = vec3(0.7, 0.1, 0.2);
    vec3 c1 = mix(ORANGE, PURPLE, noise(iTime * 0.55 + 185.43));
    vec3 c2 = mix(BROWN, RED, noise(iTime * 0.45 + 1485.34));
    return mix(c1, c2, noise(iTime * 0.5 + 432.63));
}

void mainImage( out vec4 fragColor, in vec2 fragCoord ){
    vec2 uv = (fragCoord - iResolution.xy * 0.5) / iResolution.y;
    uv = rotate2D((noise(iTime * 0.05 + 534.453) - 0.5) * TWO_PI, uv);
    
    float tiles = sin(iTime * 0.5 + 12.5) * 6.0 + 9.0;
    const int LAYERS = 6;  // ES 1.00: loop bounds must be constant
    
    vec3 pal = pallete();
    vec3 col = pal * 0.6;
    
    float scaleAnim = 0.15 * sin(iTime * 1.3 + 4324.0) + 0.2;
    vec2 cameraAnim = (vec2(noise(iTime * 0.15 + 123.25), noise(iTime * 0.2 + 1544.123)) - 0.5) * 10.0;

    float scale = 1.0;
    for(int i = 1; i <= LAYERS; ++i) {
        float thicknessAnim = 0.08 * sin(0.9 * iTime + float(i) * 0.6) + 0.1;
        
        float h = hex((scale * uv * tiles) + cameraAnim, thicknessAnim);
        vec3 c = float(i) * pal * h;
        
        c *= mix(0.9, -noise(iTime * 0.5 + 1515.11) * 0.6, step(0.5, mod(float(i), 2.0))  /* ES 1.00 has no integer % */);
        c += mix(0.2, -0.2, hex(5.0 * uv, 0.6)) * h;
   
      	col += (1.0 - length(uv)) * c;
        scale -= scaleAnim / float(LAYERS);
    }
           
    fragColor = vec4(col, 1.0);
}

void main()
{
    vec4 color = vec4(0.0, 0.0, 0.0, 1.0);
    mainImage(color, gl_FragCoord.xy);
    gl_FragColor = vec4(color.rgb * p_bright * (1.0 + p_beat * u_hit), 1.0);
}
