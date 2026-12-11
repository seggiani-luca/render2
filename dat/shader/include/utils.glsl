// definition of PI, used for equirectangular conversion and shading equations 
#define PI 3.14159265359

// alpha clip threshold for cutoff shaders
#define CLIP_THRESHOLD 0.5

/*
 * Converts a normalized direction vector into equirectangular UV coordinates.
 *
 * The direction is interpreted as a point on the unit sphere:
 * - Longitude (phi) determines the horizontal texture coordinate;
 * - Latitude (theta) determines the vertical texture coordinate.
 *
 * The resulting coordinates map the sphere onto a 2D equirectangular texture.
 *
 * Input:
 * - dir: normalized direction vector (x, y, z)
 *
 * Output:
 * - vec2: equirectangular UV coordinates (u, v), in [0, 1]
 */
vec2 dirToEquirectUV(vec3 dir) {
    // calculate longitude and latitude
    float phi = atan(dir.z, dir.x);
    float theta = asin(dir.y);

    // rescale angles to texture coordinates
    return vec2(
        phi / (2.0 * PI) + 0.5,
        theta / PI + 0.5
	);
}

// helper to sample alpha from texture
float sampleAlpha(vec2 uv, sampler2D tex, bool flag) {	
	if(flag) return texture(tex, uv).a;
	return 1.0;
}

// helper to sample color from texture
vec3 sampleTexture(vec2 uv, vec3 val, sampler2D tex, bool flag) {
	if(flag) val *= texture(tex, uv).rgb;
	return val;
}

// strength of normal mapping
#define NORMAL_DEPTH 0.4

// helper to sample normal from texture
vec3 sampleNormal(vec2 uv, sampler2D tex, bool flag) {
	if(flag) return normalize((texture(tex, uv).rgb * 2.0 - 1.0) * NORMAL_DEPTH);
	return vec3(0.0, 0.0, 1.0);
}

// helper to sample irradiance from cubemap, approximated as last mipmap
vec3 irradiance(
	vec3 N,
	vec3 ambientCol, sampler2D ambientMap, bool hasAmbientMap
) {
	vec3 col = ambientCol;	
	if(hasAmbientMap) {
		vec2 coords = dirToEquirectUV(N);
		float irradianceLod = textureQueryLevels(ambientMap) - 1; 
		col *= textureLod(ambientMap, coords, irradianceLod).rgb;
	}

	return col;
}

// helper to sample reflection color from cubemap, approximated from mipmaps
vec3 reflection(
	vec3 R, float roughness,
	vec3 ambientCol, sampler2D ambientMap, bool hasAmbientMap
) {
	vec3 col = ambientCol;	
	if(hasAmbientMap) {
		vec2 coords = dirToEquirectUV(R);
		float maxReflectionLod = textureQueryLevels(ambientMap) - 1; 
		float reflectionLod = roughness * maxReflectionLod; 
		col *= textureLod(ambientMap, coords, reflectionLod).rgb;
	}

	return col;
}


/*
 * Tonemapping function. Converts linear colors to tonemapped ones.
 */
vec3 tonemap(vec3 color) {
    return color / (color + vec3(1.0));
}

// sky LOD to use for fog
#define FOG_LOD 2

/*
 * Simulates color loss due to fog. 
 */
vec3 FogColor(
	vec3 orig, vec3 view, vec3 fogColor, float fogDensity,
	sampler2D ambientMap, bool hasAmbientMap) {
	// calculate exponential density at point
	float fog = 1.0 - exp(-fogDensity * length(view));

	// sample at horizon
	view.y = 0;
	view = normalize(view);

	// fade to skybox
	vec3 col = fogColor;	
	if(hasAmbientMap) {
		vec2 coords = dirToEquirectUV(-view);
		col *= textureLod(ambientMap, coords, FOG_LOD).rgb;
	}

	return mix(orig, col, clamp(fog, 0.0, 1.0));
}
