#include "dat/shader/include/utils.glsl"

/*
 * Lambertian diffuse term. It is expressed as:
 *
 * f_\text{lambert} = \frac{c}{\pi}
 *
 */
vec3 DiffuseLambertian(vec3 albedo) {
	return albedo / PI;
}

/*
 * Shlick-GGX microfacet geometry function approximation. It is expressed as:
 *
 * G = \frac{n \cdot v}{(n \cdot v)(1 - k) + k}
 *
 * Where:
 * - k is a remapping of \alpha, a measure of the surface roughness. For
 *   non-IBL lighting we use:
 *
 *   k = \frac{(\alpha + 1)^2}{8}
 */
float GeometrySchlickGGX(vec3 N, vec3 V, float a) {
	float NdotV = max(dot(N, V), 0.0);
	float k = ((a + 1) * (a + 1)) / 8;

	return NdotV / (NdotV * (1 - k) + k);
}

/*
 * Schlik's approximation for the Fresnel function. It is expressed as:
 *
 * F = F_0 + (1 - F_0) (1 - (h \cdot v))^5
 *
 * Where:
 * - F_0 is the response at normal incidence of the material;
 * - h is the halfway vector.
 */
vec3 FresnelSchlick(vec3 F0, vec3 H, vec3 V) {
	float HdotV = max(dot(H, V), 0.0);

	return F0 + (1.0 - F0) * pow(1.0 - HdotV, 5.0);
}

/*
 * Schlik's approximation for the Fresnel function, roughness based variation.
 */
vec3 FresnelSchlickRoughness(vec3 F0, vec3 H, vec3 V, float roughness) {
	float HdotV = max(dot(H, V), 0.0);

    return F0 + (max(vec3(1.0 - roughness), F0) - F0)
	          * pow(clamp(1.0 - HdotV, 0.0, 1.0), 5.0);
}

/*
 * Smith's method for accounting geometry function contribution on the view
 * direction and the light direction. It is expressed as:
 *
 * G = G_\text{sub}(n, v, a) G_\text{sub}(n, l, a)
 */
float GeometrySmith(vec3 N, vec3 V, vec3 L, float a) {
	float ggx1 = GeometrySchlickGGX(N, V, a);
	float ggx2 = GeometrySchlickGGX(N, L, a);
	
    return ggx1 * ggx2;
}

/*
 * GGX microfacet distribution appoximation. It is expressed as:
 *
 * D = \frac{\alpha^2}{\pi ((n \cdot h)^2 (\alpha^2 - 1) + 1)^2}
 *
 * Where:
 * - \alpha is a measure of the surface roughness.
 * - h is the halfway vector.
 */
float DistributionGGX(vec3 N, vec3 H, float a) {
	float a2 = a * a;
    float NdotH  = max(dot(N, H), 0.0);
    float NdotH2 = NdotH * NdotH;
	float denom = (NdotH2 * (a2 - 1.0) + 1.0);
	float denom2 = denom * denom;

	return a2 / (PI * denom2); 
}

/*
 * Cook-Torrance specular term. It is expressed as:
 *   
 * f_\text{cook-torrance} = \frac{DFG}{4 (\omega_o \cdot n) (\omega_i \cdot n)}
 *
 * Where:
 * - D is the aligned microfacet distribution function;
 * - F is the Fresnel function;
 * - G is the microfacet geometry function
 */
vec3 SpecularCookTorrance(
	vec3 N, vec3 V, vec3 L, vec3 H,
	float a, vec3 F0, float roughness
) {
    float D = DistributionGGX(N, H, a);
    vec3 F = FresnelSchlick(F0, H, V);
    float G = GeometrySmith(N, V, L, a);

    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);

    float denom = max(4.0 * NdotV * NdotL, 0.001);

    return (D * F * G) / denom;
}
/*
 * Cook-Torrance BRDF approximation. It is expressed as:
 *
 * f_r = k_d f_\text{lambert} + k_s f_\text{cook-torrance}
 *
 * Where:
 * - k_d is the ratio of refracted light;
 * - k_s is the ratio of reflected light;
 * - f_\text{lambert} is the lambertian diffuse term;
 * - f_\text{cook-torrance} is the Cook-Torrance specular term.
 */ 
vec3 CookTorranceBRDF(
	vec3 N, vec3 V, vec3 L, vec3 H,
	vec3 albedo, float metallic, float roughness
) {
	// calculate the alpha roughness factor
	float a = roughness * roughness;

	// approximate the response at normal incidence of the material (F0)
	vec3 F0 = mix(vec3(0.04), albedo, metallic);
	vec3 F  = FresnelSchlick(F0, H, V);

	// calculate the refracted and reflected light ratios
	vec3 ks = F;
	vec3 kd = (vec3(1.0) - ks) * (1.0 - metallic);

	// return diffuse and specular
	// k_s is already in the Cook-Torrance specular term
	return kd * DiffuseLambertian(albedo) +
		        SpecularCookTorrance(N, V, L, H, a, F0, roughness);
}

/*
 * Approximation of the split-sum environment BDRF term, precomputed in a the
 * original epic games paper. The idea is to split the reflected spectral
 * radiance (the specular term) into two integrals:
 *
 * L_r(x, \omega_o) = \int_\Omega f_r(x, \omega_i, \omega_o) L_i(x, \omega_i)
 *                                (\omega_i \cdot n) \, d \omega_i
 *
 * \sim
 *
 * \int_\Omega L_i(x, \omega_i) \, d \omega_i \circledast
 *      \int_\Omega f_r(x, \omega_i, \omega_o) (\omega_i \cdot n) \, d \omega_i
 *
 * The first part is roughly the specular contribution for the cubemap
 * (precomputed). The second part is approximated here.
 */
vec2 EnvBRDFApprox(vec3 N, vec3 V, float roughness) {
    float NdotV = max(dot(N, V), 0.0);

    const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const vec4 c1 = vec4( 1.0,  0.0425,  1.04, -0.04);
    vec4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NdotV)) * r.x + r.y;

    return vec2(
        -1.04, 1.04
    ) * a004 + r.zw;
}

/*
 * Roughly approximates ambient lighting contribution due to IBL. Takes in all
 * normal frag parameters, and computes irradiance and reflection color.
 * Approximates via the normal diffuse term, and a split-sum approximation for
 * the specular term.
 */
vec3 Ambient(
	vec3 N, vec3 V, vec3 L, vec3 H,
	vec3 albedo, float metallic, float roughness,
	vec3 ambientCol, sampler2D ambientMap, bool hasAmbientMap
) {
	// calculate irradiance
	vec3 irradiance = irradiance(
		N,
		ambientCol, ambientMap, hasAmbientMap
	);

	// calculate reflection
	vec3 R = reflect(-V, N);
	vec3 reflection = reflection(
		R, roughness,
		ambientCol, ambientMap, hasAmbientMap
	);

	// approximate the response at normal incidence of the material (F0)
	vec3 F0 = mix(vec3(0.04), albedo, metallic);
	vec3 F  = FresnelSchlickRoughness(F0, N, V, roughness);

	// calculate the refracted and reflected light ratios
	vec3 ks = F;
	vec3 kd = (vec3(1.0) - ks) * (1.0 - metallic);

	// calculate diffuse ambient lighting
	vec3 diffuse = irradiance * albedo;

	// calculate specular ambient lighting
	vec2 envBRDF = EnvBRDFApprox(N, V, roughness);
	vec3 specular = reflection * (F0 * envBRDF.x + envBRDF.y);

	// return diffuse and specular
	return kd * diffuse + specular;
}

/*
 * Computes shadow occlusion from world position of fragment, light space
 * transformation matrix and shadow map, comparing depth of the current
 * fragment to recorded depth at the same light space point.
 */
float ShadowOcclusion(vec3 worldPos, mat4 light, sampler2DShadow shadow) {
	// project world point to light space point 
	vec3 proj = (light * vec4(worldPos, 1.0)).xyz;

	// convert to texture space
	proj = proj * 0.5 + 0.5;
	if(any(lessThan(proj, vec3(0.0))) ||
	   any(greaterThan(proj, vec3(1.0))))
		return 0.0;

	// add bias to avoid acne
	proj.z -= 0.003;

	// hardware occlusion test
    return 1.0 - texture(shadow, proj);
}

/*
 * Simulates color loss due to fog. 
 */
vec3 FogColor(vec3 orig, float dist, vec3 fogColor, float fogDensity) {
	float fog = 1.0 - exp(-fogDensity * dist);

	return mix(orig, fogColor, clamp(fog, 0.0, 1.0));
}
