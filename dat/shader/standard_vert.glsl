#version 430 core

/*
 * Vert code of standard shader. What we want to do is:
 * - Take in mesh attributes, model and camera transforms;
 * - Calculate projected vertex position and pass it to gl_Position;
 * - Pass over other parameters (such as UV, normal and vertex color);
 * - Calculate other parameters (such as view direction) needed for shading.
 *
 * All of this is passed to the frag code.
 */

                                          // attribute           format
layout(location = 0) in vec3 aPos;        // vertex position     x, y, z
layout(location = 1) in vec2 aUV;         // vertex UV           u, v
layout(location = 2) in vec3 aNormal;     // vertex normal       x, y, z
layout(location = 3) in vec3 aColor;      // vertex color        r, g, b
layout(location = 4) in vec3 aTangent;    // tangent color       r, g, b
layout(location = 5) in vec3 aBitangent;  // bitangent color     r, g, b

                                          // output              format
/* gl_Position */                         // out position        x, y, z (implicit)
out vec2 vUV;                             // out UV              u, v 
out vec3 vColor;                          // out color           r, g, b
out vec3 vViewDir;                        // out view vector     x, y, z
out vec3 vWorldPos;                       // out world position  x, y, z
out mat3 vTBN;                            // out tangent matrix  mat3

                                          // uniform             format
uniform mat4 uModel;                      // model transform     matrix 
uniform mat4 uView;                       // view                matrix
uniform mat4 uProjection;                 // projection          matrix
uniform vec3 uCameraPos;                  // camera position     x, y, z

void main() {
	// calculate world position
	vec3 worldPos = vec3(uModel * vec4(aPos, 1.0));

	// calculate projected position
	gl_Position = uProjection * uView * vec4(worldPos, 1.0);

	// compute tangent space transformation matrix
	mat3 normalMatrix = mat3(transpose(inverse(uModel)));

	vec3 N = normalize(normalMatrix * aNormal);
	vec3 T = normalize(mat3(uModel) * aTangent);

	// re-orthogonalize after transformation
	T = normalize(T - dot(T, N) * N);
	vec3 B = normalize(cross(N, T));

	// preserve handedness
	vec3 transformedB = mat3(uModel) * aBitangent;
	if(dot(B, transformedB) < 0.0)
    	B = -B;

	vTBN = mat3(T, B, N);

	// pass over other parameters
	vUV = aUV;
	vColor = aColor;
	vWorldPos = worldPos;

	// calculate view direction
	vViewDir = uCameraPos - worldPos;
}
