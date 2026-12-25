#ifndef DATA_TEXTURE_H
#define DATA_TEXTURE_H

#include "data/data.h" // dataRef, dataTable, dataImport
#include "glad/glad.h" // OpenGL loader & GL types
#include <stdint.h>    // uint32_t, uintptr_t

// -- textures

// texture data type
typedef struct {
    // texture dimensions
    int width, height;

    // texture data
    uint8_t* data;

    // OpenGL texture handle
    GLuint tex;
} texture;

// set the filtering options for a texture
void textureFilter(texture* tex, int mip);

// set the color format options for a texture
void textureColor(texture* tex, int srgb);

    // print texture info
void texturePrint(void* dat);

// texture handler declarations
DATA_TABLE_DECL(texture)

#endif
