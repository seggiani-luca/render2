#version 430 core
#include "dat/shader/include/water.glsl"

/*
 * Vert code of water shader. The same as the standard vert code. Supports 
 * live vertex displacement.
 *
 * All of this is passed to the frag code.
 */

                                       // attribute            format
layout(location = 0) in vec3 aPos;     // vertex position      x, y, z
layout(location = 1) in vec2 aUV;      // vertex UV            u, v
layout(location = 2) in vec3 aNormal;  // vertex normal        x, y, z
layout(location = 3) in vec3 aColor;   // vertex color         r, g, b

                                       // output               format
/* gl_Position */                      // out position         x, y, z (implicit)
out vec2 vUV;                          // out UV               u, v 
out vec3 vNormal;                      // out normal           x, y, z
out vec3 vColor;                       // out color            r, g, b
out vec3 vViewDir;                     // out view vector      x, y, z
out vec3 vWorldPos;                    // out world position   x, y, z

                                       // uniform              format
uniform float uTime;                   // scene time           seconds
uniform mat4 uModel;                   // model transform      matrix 
uniform mat4 uView;                    // view                 matrix
uniform mat4 uProjection;              // projection           matrix
uniform vec3 uCameraPos;               // camera position      x, y, z
uniform vec3 uMetallic;                // reporposed           r, g, b (g, b unused)
uniform sampler2D uMetallicMap;        // repurposed           texture 
uniform bool uHasMetallicMap;          // repurposed map flag  bool

void main() {
	// calculate world position
	vec3 worldPos = vec3(uModel * vec4(aPos, 1.0));

	// sample texture
	vec3 metallic = sampleTexture(vUV, uMetallic, uMetallicMap, uHasMetallicMap);
	
	// extract wave components
	float amplitude = metallic.r;
	float wavelength = metallic.g;
	float speed = metallic.b;

	// sample wave and displace
	WaveSample wave = SumOfSinesWave(
		uTime,
		worldPos.xz,
		amplitude,
		wavelength,
		speed
	);

	worldPos.y += wave.height;

	// calculate projected position
	gl_Position = uProjection * uView * vec4(worldPos, 1.0);

	// pass over other parameters
	vUV = aUV;
	vNormal = wave.normal;
	vColor = aColor;
	vWorldPos = worldPos;

	// calculate view direction
	vViewDir = uCameraPos - worldPos;
}
