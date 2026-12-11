#version 430 core
#include "dat/shader/include/standard.glsl"

/*
 * Frag code of standard shader. Calculates an approximation of the rendering
 * equation:
 *
 * L_o(x, \omega_o) = L_e(x, \omega_o) + L_r(x, \omega_o)
 * L_r(x, \omega_o) = \int_\Omega f_r(x, \omega_i, \omega_o) L_i(x, \omega_i)
 *                                (\omega_i \cdot n) \, d \omega_i
 *
 * Where:
 * - x is a position along the surface of the mesh we are rendering;
 * - n is the normal of the mesh surface;
 * - \omega_o is a vector representing the outgoing light direction;
 * - \omega_i is a vector representing the incoming light direction;
 * - L_o is the total spectral radiance of light directed towards \omega_o;
 * - L_e is the emitted spectral radiance of light directed towards \omega_o;
 * - L_r is the reflected spectral radiance of light directed toward \omega_o;
 * - \Omega is an hemisphere centered on the normal of the mesh surface;
 * - f_r is the Bidirectional Reflectance Distribution Function (BRDF):
 *
 *   f_r(\omega_i, \omega_o) = \frac{d L_o(\omega_o)}{d E_i(\omega_i)}
 *
 *  Where E_i is the irradiance directed from \omega_i. The relationship to L_i
 *  is:
 *
 *  E_i = \int_\Omega L_i(\omega_i) (\omega_i \cdot n) \, d \omega_i
 *
 * To summarize, the equation expresses the basic fact that:
 *
 * outgoing light = emitted light + reflected light
 *
 * The emitted light is taken as is, assuming the mesh, at acertain point x,
 * always emits the same amount light in all directions \omega_o. The reflected
 * light is calculated by integrating the irradiance (the incoming light) over
 * the hemisphere centered on the normal of the mesh surface, multiplied by the
 * BRDF. We can think of the BRDF as a "transfer function" from irradiance (the
 * incoming light) and the outgoing light.
 */

                                  // input               format
in vec2 vUV;                      // vertex UV           u, v 
in vec3 vNormal;                  // vertex normal       x, y, z
in vec3 vColor;                   // vertex color        r, g, b
in vec3 vViewDir;                 // view vector         x, y, z
in vec3 vWorldPos;                // world position      x, y, z
in mat3 vTBN;                     // tangent matrix      mat3

                                  // output              format
out vec4 oColor;                  // out color           r, g, b, d

                                  // uniform             format
uniform vec3 uAlbedoCol;          // albedo tint         r, g, b
uniform sampler2D uAlbedoMap;     // albedo map          texture 
uniform float uEmission;          // emission factor     float 
uniform sampler2D uEmissionMap;   // emission map        texture 
uniform vec3 uMetallic;           // metallic factor     r, g, b (g, b unused)
uniform sampler2D uMetallicMap;   // metallic map        texture 
uniform vec3 uRoughness;          // roughness factor    r, g, b (g, b unused) 
uniform sampler2D uRoughnessMap;  // roughness map       texture 
uniform sampler2D uOcclusionMap;  // occlusion map       texture 
uniform sampler2D uNormalMap;     // normal map          texture 
uniform vec3 uSunDir;             // sun direction       x, y, z
uniform vec3 uSunCol;             // sun tint            r, g, b
uniform vec3 uAmbientCol;         // ambient tint        r, g, b
uniform sampler2D uAmbientMap;    // ambient map         texture
uniform bool uHasAmbientMap;      // ambient map flag    bool
uniform bool uHasAlbedoMap;       // albedo map flag     bool
uniform bool uHasMetallicMap;     // metallic map flag   bool
uniform bool uHasRoughnessMap;    // roughness map flag  bool
uniform bool uHasEmissionMap;     // emission map flag   bool
uniform bool uHasOcclusionMap;    // occlusion map flag  bool
uniform bool uHasNormalMap;       // normal map flag     bool
uniform float uExposure;          // camera exposure     float
uniform mat4 uLight;              // light space         matrix
uniform sampler2DShadow uShadow;  // shadow map          texture
uniform vec3 uFogColor;           // fog color           color
uniform float uFogDensity;        // fog density         float

void main() {
	// alpha clip
	float alpha = sampleAlpha(vUV, uAlbedoMap, uHasAlbedoMap);
	if(alpha < CLIP_THRESHOLD) discard;

	// sample textures
	vec3  albedo    = sampleTexture(vUV, uAlbedoCol, uAlbedoMap, uHasAlbedoMap) * vColor;
	vec3  emission  = sampleTexture(vUV, vec3(uEmission), uEmissionMap, uHasEmissionMap);
	float metallic  = sampleTexture(vUV, uMetallic, uMetallicMap, uHasMetallicMap).r;
	float roughness = sampleTexture(vUV, uRoughness, uRoughnessMap, uHasRoughnessMap).r;
	float occlusion = sampleTexture(vUV, vec3(1), uOcclusionMap, uHasOcclusionMap).r;
	vec3  normal    = sampleNormal(vUV, uNormalMap, uHasNormalMap);

	// preliminary definitions
	vec3 N = normalize(vTBN * normal);
	vec3 L = normalize(uSunDir);  // \omega_i of the sun 
	vec3 V = normalize(vViewDir); // \omega_o
	vec3 H = normalize(L + V);
	
	// compute ambient term 
	vec3 ambient = Ambient(
		N, V, L, H,
		albedo, metallic, roughness,
		uAmbientCol, uAmbientMap, uHasAmbientMap
	);
	vec3 Lo = ambient * occlusion;

	// compute shadow occlusion
	float shadow = ShadowOcclusion(vWorldPos, uLight, uShadow);
	
	// approximate the BRDF using the Cook-Torrance BRDF approximation
	vec3 brdf = CookTorranceBRDF(N, V, L, H, albedo, metallic, roughness);

	// approximate solution of the rendering equation
	float NdotL = max(dot(N, L), 0.0);
	Lo += (emission + brdf * uSunCol * NdotL) * (1 - shadow);

	// calculate final color
	vec3 color = Lo;

	// fog color
	color = FogColor(
		color, vViewDir, uFogColor, uFogDensity,
		uAmbientMap, uHasAmbientMap
	);

    // tonemap final color and output it
	color = tonemap(color * uExposure);
	oColor = vec4(color, 1.0);
}
