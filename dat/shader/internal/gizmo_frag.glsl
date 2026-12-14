#version 430 core
#include "dat/shader/include/standard.glsl"

/*
 * Frag code of gizmo shader. 
 */

                                  // uniform             format
uniform vec3 uAlbedoCol;          // albedo tint         r, g, b

                                  // output              format
out vec4 oColor;                  // out color           r, g, b, d

void main() {
	oColor = vec4(uAlbedoCol, 1.0f);		
}
