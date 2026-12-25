#include "data/data.h"              // dataRef, dataTable, dataImport
#include "data/decode.h"            // key-value line parsing helpers
#include "data/material/material.h" // material, blendMode, materialTable
#include "data/shader/shader.h"     // shader, uniformSend, shaderTable
#include "data/texture/texture.h"   // texture, textureTable, textureFilter
#include "exception/exception.h"    // eventLog, throw, xmalloc
#include <stdio.h>                  // FILE, printf, fprintf, fopen
#include <string.h>                 // memcpy, memset, strcmp, strncpy

// size of file line
#define MATERIAL_LINE_SIZ 256

// parses texture from .mtl file
static int parseTex(char* line, const char* key, texture** tex, int srgb) {
    char path[DAT_PATH_SIZ];

    // only if key found
    if(parseStringKey(line, key, DAT_PATH_SIZ, path)) {
        // import texture
        dataRef* ref = textureImport(path);
        if(!ref) {
            eventLog(ERROR, IO, "Couldn't load material texture at %s", path);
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

static int parseBlendMode(char* line, const char* key, blendMode* out) {
    char mode[DAT_PATH_SIZ];

    // only if key found
    if(parseStringKey(line, key, DAT_PATH_SIZ, mode)) {
        if(strcmp(mode, "opaque") == 0) {
            *out = BLEND_OPAQUE;
            return 1;
        } 
        if(strcmp(mode, "transparent") == 0) {
            *out = BLEND_TRANSPARENT;
            return 1;
        }
            
        eventLog(ERROR, IO, "Couldn't parse blend mode %s", mode);
        return 0;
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
        // blend mode
        parseBlendMode(line, "blend", &mat->blend);

        // shaders
        parseStringKey(line, "vert", DAT_PATH_SIZ, vertPath);
        parseStringKey(line, "frag", DAT_PATH_SIZ, fragPath);
        
        // opacity 
        parseFloatKey(line, "opacity", 1, (float*)&mat->opacity);

        // albedo
        parseFloatKey(line, "albedo_color", 3, (float*)&mat->albedoCol);

        // metallic, roughness and emission
        parseFloatKey(line, "metallic", 3, (float*)&mat->metallic);
        parseFloatKey(line, "roughness", 3, (float*)&mat->roughness);
        parseFloatKey(line, "emission", 1, &mat->emission);

        // water-specific parameters
        float* waterParams = (float*)&mat->metallic;
        parseFloatKey(line, "amplitude", 1, &waterParams[0]);
        parseFloatKey(line, "wavelength", 1, &waterParams[1]);
        parseFloatKey(line, "speed", 1, &waterParams[2]);
        if (!parseTex(line, "water_map", &mat->metallicMap, 0))   return 0;

        // subsurface
        parseFloatKey(line, "subsurface_color", 3, (float*)&mat->subsurfCol);

        // textures
        if (!parseTex(line, "albedo_map",     &mat->albedoMap,    1)) return 0;
        if (!parseTex(line, "metallic_map",   &mat->metallicMap,  0)) return 0;
        if (!parseTex(line, "roughness_map",  &mat->roughnessMap, 0)) return 0;
        if (!parseTex(line, "emission_map",   &mat->emissionMap,  1)) return 0;
        if (!parseTex(line, "occlusion_map",  &mat->occlusionMap, 0)) return 0;
        if (!parseTex(line, "normal_map",     &mat->normalMap,    0)) return 0;
    }

    // load matching shader
    dataRef* ref = shaderImport(vertPath, fragPath);

    if (ref) {
        mat->shader = ref->data;
    } else {
        eventLog(ERROR, IO,
            "Couldn't load material shader at paths vert: %s, frag: %s",
            vertPath, fragPath);
        return 0;
    }

    return 1;
}
