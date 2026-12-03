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

/*
 * Tonemapping function. Converts linear colors to tonemapped ones.
 */
vec3 tonemap(vec3 color) {
    return color / (color + vec3(1.0));
}
