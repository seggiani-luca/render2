#version 430 core

/*
 * Vert code of shadow mapper shader. What we want to do is simply transform
 * the vertex to scene space, then compute its position as seen from the light
 * source (sun).
 *
 * The frag code just needs to write the depth buffer. 
 */

                                       // attribute           format
layout(location = 0) in vec3 aPos;     // vertex position     x, y, z
layout(location = 1) in vec2 aUV;      // vertex UV           u, v
layout(location = 2) in vec3 aNormal;  // vertex normal       x, y, z

                                       // output         format
/* gl_Position */                      // out position   x, y, z (implicit)
out vec2 vUV;                          // out UV         u, v 

                                       // uniform        format
uniform mat4 uLight;                   // light space    matrix
uniform mat4 uModel;                   // model          matrix

void main() {
	// compute vertex position in scene
    vec3 worldPos = (uModel * vec4(aPos, 1.0)).xyz;
    vec3 worldNormal = normalize(mat3(transpose(inverse(uModel))) * aNormal);

	// add a normal offset to avoid acne
    worldPos += worldNormal * 0.05;

	// calculate projected position seen from light
    gl_Position = uLight * vec4(worldPos, 1.0);
	
	// pass over other parameters
    vUV = aUV;
}
