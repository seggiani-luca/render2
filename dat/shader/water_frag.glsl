#version 430 core
#include "dat/shader/include/lib.glsl"

/*
 * Frag code of water shader. Simulates a water surface with waves using the
 * sum of sines approximation. TODO: use a water surface shading method
 *
 * The shader metallic input is repurposed into 3 components:
 * - r is used as wave amplitude;
 * - g is used as wave wavelength;
 * - b is used as wave speed.
 */

                                  // input               format
in vec2 vUV;                      // vertex UV           u, v 
in vec3 vNormal;                  // vertex normal       x, y, z
in vec3 vColor;                   // vertex color        r, g, b
in vec3 vViewDir;                 // view vector         x, y, z

                                  // output              format
out vec4 oColor;                  // out color           r, g, b, d

                                  // uniform             format
uniform float uTime;              // scene time          seconds
uniform float uOpacity;           // opacity             float
uniform vec3 uAlbedoCol;          // albedo tint         r, g, b
uniform sampler2D uAlbedoMap;     // albedo map          texture 
uniform float uEmission;          // emission factor     float 
uniform sampler2D uEmissionMap;   // emission map        texture 
uniform vec3 uMetallic;           // reporposed          r, g, b (g, b unused)
uniform sampler2D uMetallicMap;   // repurposed          texture 
uniform vec3 uRoughness;          // roughness factor    r, g, b (g, b unused) 
uniform sampler2D uRoughnessMap;  // roughness map       texture 
uniform vec3 uSunDir;             // sun direction       x, y, z
uniform vec3 uSunCol;             // sun tint            r, g, b
uniform vec3 uAmbientCol;         // ambient tint        r, g, b
uniform sampler2D uAmbientMap;    // ambient map         texture
uniform bool uHasAmbientMap;      // ambient map flag    bool
uniform bool uHasAlbedoMap;       // albedo map flag     bool
uniform bool uHasMetallicMap;     // metallic map flag   bool
uniform bool uHasRoughnessMap;    // roughness map flag  bool
uniform bool uHasEmissionMap;     // emission map flag   bool
uniform float uExposure;          // camera exposure     float

// struct for wave sample
struct WaveSample {
	float height;
	vec2 gradient;
	vec3 normal;
};

/*
 * Generates a single sinusoidal wave, used for the sum of sines approximation
 * for wave simulation. It is expressed as:
 *
 * W_i(x, y, t) = A_i \sin(D_i \cdot (x, y) w_i + t \phi_i)
 *
 * where:
 * - W_i is the specific wave we are sampling, at point (x, y) at time t;
 * - A_i is the amplitude of the wave;
 * - D_i is the direction of the wave;
 * - w_i is the frequency of the wave, computed as \frac{2 \pi}{L} where L is
 * the wavelength;
 * - \phi_i is the phase relation to time, computed as S w_i where S is the
 *   wave speed.
 */
WaveSample SineWave(
	float time, vec2 uv,
	float amplitude, float wavelength, float speed, vec2 direction
) {
	float frequency = 2.0 * PI / wavelength;
	float phaseRelation = speed * frequency;
	float phase = dot(direction, uv) * frequency + time * phaseRelation;

	// compute height and normal
	WaveSample wave;
	wave.height = amplitude * sin(phase);
	wave.gradient = amplitude * normalize(direction) * frequency * cos(phase); 

	return wave;
}

// fixed number of wave samples in sum of sines wave approximation
#define WAVE_SAMPLES 5

/*
 * Approximates a wave simulation via the sum of sines approximation. It is
 * expressed as:
 *
 * W(x, y, t) = \sum_i W_i(x, y, t)
 *
 * where:
 *
 * W_i(x, y, t) = A_i \sin(D_i \cdot (x, y) w_i + t \phi_i)
 *
 * is the singular wave sample, at point (x, y) at time t.
 *
 * A fixed number of samples is computed (specified in WAVE_SAMPLES), with
 * the direction angle increment approximately equal to the golden angle, and
 * other parameters but time decreasing over successive iterations.
 */
WaveSample SumOfSinesWave(
	float time, vec2 uv,
	float amplitude, float wavelength, float speed
) {
	WaveSample wave;
	wave.height = 0.0;
	wave.gradient = vec2(0.0);

	// sample WAVE_SAMPLES samples
    for(int i = 0; i < WAVE_SAMPLES; i++) {
		// angle change approximately the golden angle 
        float angle = float(i) * 2.39996323;
        vec2 direction = vec2(cos(angle), sin(angle));

		// integrate sample
        WaveSample sub = SineWave(
            time, uv,
            amplitude, wavelength,
            speed, direction
        );

		wave.height += sub.height;
		wave.gradient += sub.gradient;

		// next sample
        amplitude *= 0.5;
        wavelength *= 0.5;
        speed *= 1.1;
    }

	// convert gradient to normal
	wave.normal = normalize(vec3(-wave.gradient.x, -wave.gradient.y, 1.0));

    return wave;
}

void main() {
	// sample textures
	vec3  albedo    = sampleTexture(vUV, uAlbedoCol, uAlbedoMap, uHasAlbedoMap) * vColor;
	vec3  emission  = sampleTexture(vUV, vec3(uEmission), uEmissionMap, uHasEmissionMap);
	vec3  metallic  = sampleTexture(vUV, uMetallic, uMetallicMap, uHasMetallicMap);
	float roughness = sampleTexture(vUV, uRoughness, uRoughnessMap, uHasRoughnessMap).r;
	
	// extract wave components
	float amplitude = metallic.r;
	float wavelength = metallic.g;
	float speed = metallic.b;

	// sample the wave
	WaveSample wave = SumOfSinesWave(
		uTime, vUV,
		amplitude, wavelength, speed
	);

	// preliminary definitions
	vec3 N = normalize(wave.normal); // n
	vec3 L = normalize(uSunDir);     // \omega_i of the sun 
	vec3 V = normalize(vViewDir);    // \omega_o
	vec3 H = normalize(L + V);

	// approximate solution of the rendering equation
	vec3 Lo = albedo;

	// include ambient term
	vec3 ambient = Ambient(
		N, V, L, H,
		albedo, 0.0, roughness,
		uAmbientCol, uAmbientMap, uHasAmbientMap
	);
	Lo += ambient;

	// calculate final color
	vec3 color = Lo;

    // tonemap final color and output it
	color = tonemap(color * uExposure);
	oColor = vec4(color, uOpacity);
}
