#version 430 core
#include "dat/shader/include/utils.glsl"

/*
 * Frag code of equirectangular skybox shader. What we want to do is:
 * - Take in the sky direction interpolated from the vertex shader;
 * - Convert the direction into equirectangular UV coordinates;
 * - Sample the diffuse texture using those coordinates;
 * - Apply the diffuse color multiplier;
 * - Output the final skybox color.
 */

                                // input             format
in vec3 skyDir;                 // in sky vector     x, y, z

                                // output            format
out vec4 oColor;                // out               r, g, b

                                // uniform           format
uniform vec3 uAlbedoCol;        // diffuse           r, g, b
uniform sampler2D uAlbedoMap;   // diffuse map       texture
uniform bool uHasAlbedoMap;     // diffuse map flag  bool
uniform float uExposure;        // camera exposure   float

void main() {
    // discard if no diffuse map is assigned
    if(!uHasAlbedoMap) discard;

    // normalize direction and convert it to equirectangular UV coordinates
    vec2 skyUV = dirToEquirectUV(normalize(skyDir));

    // sample diffuse map and apply color multiplier
    vec3 color = uAlbedoCol * textureLod(uAlbedoMap, skyUV, 0.0).rgb;

    // tonemap final color and output it
	color = tonemap(color * uExposure);
    oColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
