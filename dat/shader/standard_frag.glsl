#version 420 core
#include "dat/shader/include/lib.glsl"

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

                                  // output              format
out vec4 oColor;                  // out color           r, g, b, d

                                  // uniform             format
uniform vec3 uAlbedoCol;          // albedo tint         r, g, b
uniform sampler2D uAlbedoMap;     // albedo map          texture 
uniform float uEmission;          // emission factor     float 
uniform sampler2D uEmissionMap;   // emission map        texture 
uniform float uMetallic;          // metallic factor     float
uniform sampler2D uMetallicMap;   // metallic map        texture 
uniform float uRoughness;         // roughness factor    float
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
vec3 SpecularCookTorrance(vec3 N, vec3 V, vec3 L, vec3 H, float a, vec3 F0) {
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

	// k_s is already in the Cook-Torrance specular term
	return kd * DiffuseLambertian(albedo) +
		        SpecularCookTorrance(N, V, L, H, a, F0);
}

// helper to sample alpha from texture
float sampleAlpha(sampler2D tex, bool flag) {	
	if(flag) return texture(tex, vUV).a;
	return 1.0;
}

// helper to sample color from texture
vec3 sampleTexture(vec3 val, sampler2D tex, bool flag) {
	if(flag) val *= texture(tex, vUV).rgb;
	return val;
}

// helper to sample factor from texture
float sampleFactor(float val, sampler2D tex, bool flag) {
	if(flag) val *= texture(tex, vUV).r;
	return val;
}

void main() {
	// alpha clip
	float alpha = sampleAlpha(uAlbedoMap, uHasAlbedoMap);
	if(alpha < CLIP_THRESHOLD) discard;

	// sample textures
	vec3  albedo    = sampleTexture(uAlbedoCol, uAlbedoMap, uHasAlbedoMap) * vColor;
	vec3  emission  = sampleTexture(vec3(uEmission), uEmissionMap, uHasEmissionMap);
	float metallic  = sampleFactor(uMetallic, uMetallicMap, uHasMetallicMap);
	float roughness = sampleFactor(uRoughness, uRoughnessMap, uHasRoughnessMap);
	
	// preliminary definitions
	vec3 N = normalize(vNormal);  // n
	vec3 L = normalize(uSunDir);  // \omega_i of the sun 
	vec3 V = normalize(vViewDir); // \omega_o
	vec3 H = normalize(L + V);

	// approximate the BRDF using the Cook-Torrance BRDF approximation
	vec3 brdf = CookTorranceBRDF(N, V, L, H, albedo, metallic, roughness);

	// approximate solution of the rendering equation
	float NdotL = max(dot(N, L), 0.0);
	vec3 Lo = emission + brdf * uSunCol * NdotL;

	// TODO remove approximate ambient
	vec3 ambient = uAmbientCol;
	if (uHasAmbientMap)
		ambient *= texture(uAmbientMap, vUV).rgb;
	vec3 ambientLight = ambient * albedo * (1.0 - metallic);
	Lo += ambientLight;

	// calculate final color
	vec3 color = Lo;

	// output final color
	oColor = vec4(color, 1.0);
}
