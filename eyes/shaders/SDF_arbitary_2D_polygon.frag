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


float cross2d(vec2 v0, vec2 v1) {
    return v0.x*v1.y - v0.y*v1.x;
}



// signed distance to a 2D polygon
// adapted from triangle
// https://iquilezles.org/articles/distfunctions2d
// GLSL ES 1.00 has no array types in signatures nor array constructors, and the C2's GPU wants
// arrays indexed by the loop counter only: so one edge at a time, the polygon as its points.
void polyEdge(vec2 a, vec2 b, vec2 p, inout float d, inout int wn) {
    vec2 e = b - a;
    vec2 v = p - a;
    vec2 pq = v - e*clamp( dot(v,e)/dot(e,e), 0.0, 1.0 );
    d = min( d, dot(pq, pq) );
    //winding number
    // from http://geomalgorithms.com/a03-_inclusion.html
    bool cond1= 0. <= v.y;
    bool cond2= 0. > (p - b).y;
    float val3= cross2d(e,v); //isLeft
    wn+= cond1 && cond2 && val3>0. ? 1 : 0; // have  a valid up intersect
    wn-= !cond1 && !cond2 && val3<0. ? 1 : 0; // have  a valid down intersect
}

float sdPoly( vec2 p0, vec2 p1, vec2 p2, vec2 p3, vec2 p4, in vec2 p ) {
    float d = 1e20;
    int wn = 0;
    polyEdge(p0, p1, p, d, wn);
    polyEdge(p1, p2, p, d, wn);
    polyEdge(p2, p3, p, d, wn);
    polyEdge(p3, p4, p, d, wn);
    polyEdge(p4, p0, p, d, wn);   // add more points: an edge each, the last back to the first
    float s= wn == 0 ? 1. : -1.;
    return sqrt(d) * s;
}

void mainImage( out vec4 fragColor, in vec2 fragCoord )
{
	vec2 p = (2.0*fragCoord.xy-iResolution.xy)/iResolution.y;
	p *= 1.5;
    
	vec2 v1 = cos( iTime + vec2(0.0,2.00) + 0.0 );
	vec2 v2 = cos( iTime + vec2(0.0,1.50) + 1.5 );
	vec2 v3 = cos( iTime + vec2(0.0,3.00) + 4.0 );
	vec2 v4 = cos( iTime + vec2(0.0,2.00) - 2.0 );
    vec2 v5 = cos( iTime + vec2(0.0,1.00) - 1.0 );
    
	float d = sdPoly(v1, v2, v3, v4, v5, p );

    vec3 col = vec3(1.0) - sign(d)*vec3(0.1,0.4,0.7);
	col *= 1.0 - exp(-2.0*abs(d));
	col *= 0.8 + 0.2*cos(120.0*d);
	col = mix( col, vec3(1.0), 1.0-smoothstep(0.0,0.02,abs(d)) );
   
	fragColor = vec4(col,1.0);
}

void main()
{
    vec4 color = vec4(0.0, 0.0, 0.0, 1.0);
    mainImage(color, gl_FragCoord.xy);
    gl_FragColor = vec4(color.rgb * p_bright * (1.0 + p_beat * u_hit), 1.0);
}
