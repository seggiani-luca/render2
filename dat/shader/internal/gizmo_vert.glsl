#version 430 core

/*
 * Vert code of gizmo shader.
 * All of this is passed to the frag code.
 */

                                          // attribute           format
layout(location = 0) in vec3 aPos;        // vertex position     x, y, z

                                          // output              format
/* gl_Position */                         // out position        x, y, z (implicit)

                                          // uniform             format
uniform mat4 uModel;                      // model transform     matrix 
uniform mat4 uView;                       // view                matrix
uniform mat4 uProjection;                 // projection          matrix

void main() {
	// calculate world position
	vec3 worldPos = vec3(uModel * vec4(aPos, 1.0));

	// calculate projected position
	gl_Position = uProjection * uView * vec4(worldPos, 1.0);
}
