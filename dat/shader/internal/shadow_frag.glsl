#version 430 core
#include "dat/shader/include/standard.glsl"

/*
 * Frag code of shadow mapper shader. OpenGL writes the depth buffer by itself,
 * so this is mostly free space.
 */

                                  // input               format
in vec2 vUV;                      // vertex UV           u, v 

                                  // uniform             format
uniform sampler2D uAlbedoMap;     // albedo map          texture 
uniform bool uHasAlbedoMap;       // albedo map flag     bool

void main() {
	// alpha clip
	float alpha = sampleAlpha(vUV, uAlbedoMap, uHasAlbedoMap);
	if(alpha < CLIP_THRESHOLD) discard;
}
