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


void mainImage( out vec4 fragColor, in vec2 fragCoord )
{
	vec2 uv = fragCoord.xy / iResolution.xy;
    float s1 = 0.5+0.5*sin(iTime+uv.x*3.1415*(sin(iTime)+4.0));
    float s2 = 0.5+0.25*sin(iTime+uv.x*3.1415*(sin(iTime)*2.0+2.0));
    float r = pow(1.0-sqrt( abs(uv.y-s1)),1.5 );
    float g = pow(1.0-sqrt( abs(uv.y-s2)),1.5 );
    float b = 1.5*(r+g);
	fragColor = vec4( r,g,b,1 );
}

void main()
{
    vec4 color = vec4(0.0, 0.0, 0.0, 1.0);
    mainImage(color, gl_FragCoord.xy);
    gl_FragColor = vec4(color.rgb * p_bright * (1.0 + p_beat * u_hit), 1.0);
}
