#include "data/data.h"              // dataRef, dataTable, dataImport
#include "data/material/material.h" // material, blendMode, materialTable
#include "data/texture/texture.h"   // texture, textureTable, textureFilter
#include "exception/exception.h"    // eventLog, throw, xmalloc
#include <stdio.h>                  // FILE, printf, fprintf, fopen
#include <stdlib.h>                 // malloc, calloc, realloc, free, exit
#include <string.h>                 // memcpy, memset, strcmp, strncpy

extern int materialDecode(material* material, FILE* file);

void materialPrint(void* dat) {
    material* mat = (material*)dat;
    printf("Material (opacity: %f)", mat->opacity);
}

void* material_import(FILE* file) {
    // initialize material 
    material* new_material = xmalloc(sizeof(material));
    memset(new_material, 0, sizeof(material));

    if(!materialDecode(new_material, file)) {
        eventLog(ERROR, IO, "Couldn't parse material");
        free(new_material);
        return NULL;
    }

    return new_material;
}

void material_free(void* dat) {
    if(!dat) return;

    material* mat = (material*)dat;
    if(mat->albedoMap) textureFree(mat->albedoMap);
    if(mat->metallicMap) textureFree(mat->metallicMap);
    if(mat->roughnessMap) textureFree(mat->roughnessMap);
    if(mat->occlusionMap) textureFree(mat->occlusionMap);
    if(mat->normalMap) textureFree(mat->normalMap);

    free(dat);
}

// material handler implementations
DATA_TABLE_IMPL(material)
