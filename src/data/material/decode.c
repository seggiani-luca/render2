#include "material.h"
#include "../decode.h"

// size of file line
#define MATERIAL_LINE_SIZ 256

// parses texture from .mtl file
int parseTex(char* line, const char* key, texture** tex, int srgb) {
	char path[DAT_PATH_SIZ];

	// only if key found
	if(parseStringKey(line, key, DAT_PATH_SIZ, path)) {
		// import texture
		dataRef* ref = textureImport(path);
		if(!ref) {
			logEvent(ERROR, IO, "Couldn't load material texture at %s", path);
			return 0;
		} 

		// set to SRGB if needed
		if(srgb) textureColor(ref->data, 1);

		// assign
		*tex = ref->data;

		return 1;
	}

	return 1; // not present, not an error
}

// imports a material definition
int materialDecode(material* mat, FILE* file) {
	char line[MATERIAL_LINE_SIZ];

	// shader paths
	char vertPath[DAT_PATH_SIZ] = {0};
	char fragPath[DAT_PATH_SIZ] = {0};

	while (fgets(line, MATERIAL_LINE_SIZ, file)) {
		// shaders
		parseStringKey(line, "vert", DAT_PATH_SIZ, vertPath);
		parseStringKey(line, "frag", DAT_PATH_SIZ, fragPath);

		// albedo
		parseFloatKey(line, "albedo_color", 3, (float*)&mat->albedoCol);

		// metallic, roughness and emission
		parseFloatKey(line, "metallic", 1, &mat->metallic);
		parseFloatKey(line, "roughness", 1, &mat->roughness);
		parseFloatKey(line, "emission", 1, &mat->emission);

		// subsurface
		parseFloatKey(line, "subsurface_color", 3, (float*)&mat->subsurfCol);

		// textures
		if (!parseTex(line, "albedo_map", &mat->albedoMap, 1))       return 0;
		if (!parseTex(line, "metallic_map", &mat->metallicMap, 0))   return 0;
		if (!parseTex(line, "roughness_map", &mat->roughnessMap, 0)) return 0;
		if (!parseTex(line, "emission_map", &mat->emissionMap, 0))   return 0;

	}

	// load matching shader
	dataRef* ref = shaderImport(vertPath, fragPath);

	if (ref) {
		mat->shader = ref->data;
	} else {
		logEvent(ERROR, IO,
			"Couldn't load material shader at paths vert: %s, frag: %s",
			vertPath, fragPath);
		return 0;
	}

	return 1;
}
