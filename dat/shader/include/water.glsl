#include "dat/shader/include/standard.glsl"

// a value, 0 to 1, which encodes approximate water depth: 0 is shallow, 1 is deepest
#define WATER_DEPTH 0.8

/*
 * Water shading approximation. It is expressed as:
 *
 * f_r = F L_\text{reflection} + (1 - F) L_\text{transmission}
 *
 * Where:
 * - F is the Fresnel term with appropiate response at normal incidence;
 * - L_\text{reflection} is reflected light;
 * - L_\text{transmission} is transmitted light.
 */ 
vec3 WaterBRDF(
	vec3 N, vec3 V, vec3 L, vec3 H,
	vec3 albedo, float roughness
) {
	float a = roughness * roughness;
	
	// approximate the response at normal incidence of the material (F0)
    vec3 F0 = vec3(0.0204);
	vec3 F  = FresnelSchlick(F0, H, V);

	// calculate transmission and reflection
	vec3 Lt = albedo * (1 - WATER_DEPTH);
    vec3 Lr = SpecularCookTorrance(
        N, V, L, H, a, F0, roughness
    );

	// output final color
	return F * Lr + (1 - F) * Lt;
}

/*
 * Roughly approximates water ambient lighting contribution due to IBL. Same as
 * the non-water version of this. Transmission is really rough: it samples the
 * environment in the opposite normal direction.
 */
vec3 WaterAmbient(
    vec3 N, vec3 V, vec3 L, vec3 H,
	vec3 albedo, float roughness,
    vec3 ambientCol, sampler2D ambientMap, bool hasAmbientMap
) {
	// calculate reflection
    vec3 R = reflect(-V, N);
    vec3 reflected = reflection(
        R, roughness,
        ambientCol, ambientMap, hasAmbientMap
    );

	// approximate the response at normal incidence of the material (F0)
    vec3 F0 = vec3(0.0204);
    vec3 F = FresnelSchlickRoughness(
        F0, N, V, roughness
    );

	// calculate transmitted ambient lighting
	vec3 Lt = irradiance(
		-N,
		ambientCol, ambientMap, hasAmbientMap
	) * (1 - WATER_DEPTH); // completely irrealistic but looks better

	// calculate reflected ambient lighting
    vec2 envBRDF = EnvBRDFApprox(N, V, roughness);
    vec3 Lr = reflected * (F0 * envBRDF.x + envBRDF.y);

	// output final color
	return F * Lr + (1 - F) * Lt;
}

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
#define WAVE_SAMPLES 8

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

		// wave dragging
		uv += wave.gradient * 0.1;

		// next sample (random numbers from Acerola)
        amplitude *= 0.6;
        wavelength *= 0.7;
    	speed *= 1.05;
	}

	// convert gradient to normal
	wave.normal = normalize(vec3(
		-wave.gradient.x,
		1.0,
		-wave.gradient.y
	));

    return wave;
}

// threshold for foam breakup
#define FOAM_THRESHOLD 0.17

// edge width of foam breakup
#define FOAM_WIDTH 0.05

// density of water surface foam
#define FOAM_THICKNESS 0.7

/*
 * Approximates foam distribution from local wave height in [-amplitude,
 * +amplitude].
 */
float Foam(WaveSample wave, float density) {
	float slope = length(wave.gradient);
	float threshold = mix(FOAM_THRESHOLD, 0.0, density);
	float foam = smoothstep(
		threshold,
		threshold + FOAM_WIDTH,
		slope
	);

	return foam * FOAM_THICKNESS;
}
