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

/*
 * Arbitrary Regular Polygons
 * 
 * Copyright (C) 2018  Alexander Kraus <nr4@z10.info>
 * 
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * 
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

// Update 1: Changed antialiasing like FabriceNeyret2 suggested
// Update 2: Removed loop from dpoly_min (compare comment from FabriceNeyret2).
// Update 3: Fabrice's second comment.
// Update 4: Added borders again

const float pi = acos(-1.);
const vec3 c = vec3(1.,0.,-1.);

// hash function
float r(vec2 a0)
{
    return fract(sin(dot(a0.xy ,vec2(12.9898,78.233)))*43758.5453);
}

// compute distance to regular polygon
float dpoly_min(vec2 x, float N, float R)
{
    float d = 2.*pi/N,
        t = mod(acos(x.x/length(x)), d)-.5*d;
    return R-length(x)*cos(t)/cos(.5*d);
}

#define A iResolution.y
#define B 3./Y
#define S(v) smoothstep(-1.5/A,1.5/A,v)
void mainImage( out vec4 fragColor, in vec2 fragCoord )
{
    float a = .1; // tile size
     vec2 uv = fragCoord/A+.5,
        x = mod(uv, a)-.5*a, y = uv-x; // we want many polygons
    
    //random number of edges and random rotation
    float p = 5.*r(y)*iTime,
        k = cos(p), s = sin(p),
        d = dpoly_min(mat2(k,s,-s,k)*x, 3.+floor(5.*r(y)), .45*a); 
    
    //set random colors
    vec3 col = .5 + .5*cos(p+uv.xyx+vec3(0.,2.,4.));
    fragColor = vec4(col*mix(S(d),1.,.5)+S(-abs(.5*d)),1.);
}

void main()
{
    vec4 color = vec4(0.0, 0.0, 0.0, 1.0);
    mainImage(color, gl_FragCoord.xy);
    gl_FragColor = vec4(color.rgb * p_bright * (1.0 + p_beat * u_hit), 1.0);
}
