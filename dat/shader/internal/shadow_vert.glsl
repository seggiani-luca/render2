#version 430 core

/*
 * Vert code of shadow mapper shader. What we want to do is simply transform
 * the vertex to scene space, then compute its position as seen from the light
 * source (sun).
 *
 * The frag code just needs to write the depth buffer. 
 */

                                    // attribute      format
layout(location = 0) in vec3 aPos;  // vertex         x, y, z

                                    // uniform        format
uniform mat4 uLight;                // light space    matrix
uniform mat4 uModel;                // model          matrix

void main() {
	// compute vertex position in scene
    vec4 worldPos = uModel * vec4(aPos, 1.0);

	// calculate projected position seen from light
    gl_Position = uLight * worldPos;
}
