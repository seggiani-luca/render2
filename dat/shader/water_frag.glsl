#version 430 core
#include "dat/shader/include/water.glsl"

/*
 * Frag code of water shader. Simulates a water surface with waves using the
 * sum of sines approximation. Surface shading is done via a rough
 * transmittance and reflection approximation:
 *
 * f_r = F L_\text{reflection} + (1 - F) L_\text{transmission}
 *
 * The shader metallic input is repurposed into 3 components:
 * - r is used as wave amplitude;
 * - g is used as wave wavelength;
 * - b is used as wave speed.
 */

                                  // input                format
in vec2 vUV;                      // vertex UV            u, v 
in vec3 vColor;                   // vertex color         r, g, b
in vec3 vViewDir;                 // view vector          x, y, z
in vec3 vWorldPos;                // world position       x, y, z

                                  // output               format
out vec4 oColor;                  // out color            r, g, b, d

                                  // uniform              format
uniform float uTime;              // scene time           seconds
uniform float uOpacity;           // opacity              float
uniform vec3 uAlbedoCol;          // albedo tint          r, g, b
uniform sampler2D uAlbedoMap;     // albedo map           texture 
uniform float uEmission;          // emission factor      float 
uniform sampler2D uEmissionMap;   // emission map         texture 
uniform vec3 uMetallic;           // reporposed           r, g, b (g, b unused)
uniform sampler2D uMetallicMap;   // repurposed           texture 
uniform vec3 uRoughness;          // roughness factor     r, g, b (g, b unused) 
uniform sampler2D uRoughnessMap;  // roughness map        texture 
uniform vec3 uSunDir;             // sun direction        x, y, z
uniform vec3 uSunCol;             // sun tint             r, g, b
uniform vec3 uAmbientCol;         // ambient tint         r, g, b
uniform sampler2D uAmbientMap;    // ambient map          texture
uniform bool uHasAmbientMap;      // ambient map flag     bool
uniform bool uHasAlbedoMap;       // albedo map flag      bool
uniform bool uHasMetallicMap;     // repurposeed map flag bool
uniform bool uHasRoughnessMap;    // roughness map flag   bool
uniform bool uHasEmissionMap;     // emission map flag    bool
uniform float uExposure;          // camera exposure      float
uniform mat4 uLight;              // light space         matrix
uniform sampler2DShadow uShadow;  // shadow map          texture
uniform vec3 uFogColor;           // fog color           color
uniform float uFogDensity;        // fog density         float

void main() {
	// sample textures
	vec3  albedo    = sampleTexture(vUV, uAlbedoCol, uAlbedoMap, uHasAlbedoMap) * vColor;
	vec3  emission  = sampleTexture(vUV, vec3(uEmission), uEmissionMap, uHasEmissionMap);
	float roughness = sampleTexture(vUV, uRoughness, uRoughnessMap, uHasRoughnessMap).r;

	// sample water param. texture
	vec3 metallic = sampleTexture(vUV, uMetallic, uMetallicMap, uHasMetallicMap);
	
	// extract wave components
	float amplitude = metallic.r;
	float wavelength = metallic.g;
	float speed = metallic.b;

	// sample wave for normal 
	WaveSample wave = SumOfSinesWave(
		uTime,
		vWorldPos.xz,
		amplitude,
		wavelength,
		speed
	);

	// preliminary definitions
	vec3 N = normalize(wave.normal); // n
	vec3 L = normalize(uSunDir);     // \omega_i of the sun 
	vec3 V = normalize(vViewDir);    // \omega_o
	vec3 H = normalize(L + V);

	// compute ambient term
	vec3 ambient = WaterAmbient(
		N, V, L, H,
		albedo, roughness,
		uAmbientCol, uAmbientMap, uHasAmbientMap
	);
	vec3 Lo = ambient;
	
	// compute shadow occlusion
	float shadow = ShadowOcclusion(vWorldPos, uLight, uShadow) * 0.5;

	// approximate water rendering 
	vec3 waterBrdf = WaterBRDF(N, V, L, H, albedo, roughness);
	
	// approximate foam rendering (made up, white and less glossy)
	vec3 foamBrdf = CookTorranceBRDF(N, V, L, H,
			vec3(1.0), 0.0, roughness * 2);

	// mix water and foam
	float foam = Foam(wave, vColor.r);
	vec3 brdf = mix(waterBrdf, foamBrdf, foam); 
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
	oColor = vec4(color, uOpacity);
}
