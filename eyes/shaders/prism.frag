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

// adapted from the pyramide https://www.shadertoy.com/view/Md3XW8 
// and cube version : https://www.shadertoy.com/view/Xs33RH

                                              // draw segment [a,b]
#define L  *I; o-= 3e-3 / length( clamp( dot(u-a,v=b-a)/dot(v,v), 0.,1.) *v - u+a );
#define P  ; b=c= vec2(r.x,-1)/(4.+r.y) L b=a L  a=c;  a=c L a=c; r*= mat2(.5,.87,-.87,.5);


void mainImage(out vec4 o, vec2 v)
{
	vec2  I=vec2(1,-1), a, b,c=iResolution.xy, 
         u = (v+v-c)/c.y,
         r = sin(iDate.w-.8*I); r += I*r.yx  
    P  o-=o++        // just to initialize a
	P P P P P P          // 3*3 segments  
}

void main()
{
    vec4 color = vec4(0.0, 0.0, 0.0, 1.0);
    mainImage(color, gl_FragCoord.xy);
    gl_FragColor = vec4(color.rgb * p_bright * (1.0 + p_beat * u_hit), 1.0);
}
