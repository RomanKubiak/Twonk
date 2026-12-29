// Converted from Shadertoy for c2app (GLSL ES 1.00) by eyes/shaders/tools/shadertoy2c2.py.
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

#define FALLOFF_START 1.0
#define DECAY_START 0.1
#define DECAY 1.0

#define GRIDW 0.02

#define GRID_R 0.672443156957688
#define GRID_G 0.0103298230296269
#define GRID_B 0.246201326707835
#define FALLOFF_GRID 0.75

//#define GRID_R 0.0544802764424424
//#define GRID_G 0.0
//#define GRID_B 0.0761853814813079

float sRGB(float x) {
    if (x <= 0.00031308)
        return 12.92 * x;
    else
        return 1.055*pow(x,(1.0 / 2.4) ) - 0.055;
}

float saw(float t) {
 	return t - floor(t);   
}

float tri(float t) {
    return 2.0 * abs(t - floor(t + 0.5));
}

float grid(vec2 pix, float t) {
    
    float d = t + (pix.y / 30.0) + sin(pix.x * 500.0);
    
    float distortion = (sin(d * 400.0) + (sin(d * 600.0) / 2.0) + (sin(d * 800.0) / 3.0)) / 4.0;
    
    //float w = max(0.0, tri((pix.x + distortion) / 8.0) - (1.0 - GRIDW)) / GRIDW;
    //float h = max(0.0, tri((pix.y + distortion) / 8.0) - (1.0 - GRIDW)) / GRIDW;
    
    float w = tri((pix.x + distortion) / 50.0);
    float h = tri((pix.y + distortion) / 50.0);
    
    
    float power = 1.0 + 0.25 * tri(pix.y / 50.0 + t / 6.0);
    
    float falloff = power * FALLOFF_GRID;
    
    float dist = min(w, h) * 25.0;
    
    
    
    //return min(power, max(w, h)
    return min(power, power * (falloff * falloff) / (dist * dist));

    
    //return w;
}

float electron_beam(vec2 pix, float t) {

    
    float beam_x = (cos(t * 1.0) * 250.0 + 1.0) / 2.0;
    float beam_y = (sin(t * 10.0 / 9.0) * 200.0 + 1.0) / 2.0;

    float dist = distance(pix, vec2(beam_x, beam_y));
    
    float power = 1.0 - (min(iTime - t, DECAY) / DECAY);
    
    float falloff = power * FALLOFF_START;
    
    return min(power, power * (falloff * falloff) / (dist * dist));
}

void mainImage( out vec4 fragColor, in vec2 fragCoord )
{
   
    
    
    vec2 center = iResolution.xy / 2.0;
    
    float scale = 512.0 / iResolution.x;
    
    vec2 uv = (fragCoord - center) * scale;
    
    
        
    float beam = 0.0;
    
    float t = 0.0;
    for (int i = 0; i < 100; i++) {
        beam += electron_beam(uv, iTime - t);
        t += 0.01;
    }
    
    vec2 uv_r = uv - vec2(sin(iTime / 5.0 + uv.y / 100.0) * 2.0, sin(uv.x / 75.0 + iTime / 8.0));
    vec2 uv_g = uv;
    vec2 uv_b = uv + vec2(sin(iTime / 4.0 + uv.y / 100.0) * 2.0, cos(uv.x / 50.0 + iTime / 4.0));
    
    float grid_r = grid(uv_r, iTime) * GRID_R;
    float grid_g = grid(uv_g, iTime - 0.1) * GRID_G;
    float grid_b = grid(uv_b, iTime + 0.1) * GRID_B;
    
    vec3 grid_col = vec3(sRGB(grid_r), sRGB(grid_g), sRGB(grid_b));
    vec3 beam_col = vec3(sRGB(beam * 0.25), sRGB(beam), sRGB(beam));
    
    fragColor = vec4(grid_col + beam_col, 1.0);
}

void main()
{
    vec4 color = vec4(0.0, 0.0, 0.0, 1.0);
    mainImage(color, gl_FragCoord.xy);
    gl_FragColor = vec4(color.rgb * p_bright * (1.0 + p_beat * u_hit), 1.0);
}
