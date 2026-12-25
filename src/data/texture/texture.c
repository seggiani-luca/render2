#include "data/data.h"            // dataRef, dataTable, dataImport
#include "data/texture/texture.h" // texture, textureTable, textureFilter
#include "exception/exception.h"  // eventLog, throw, xmalloc
#include "render/render.h"        // renderScene, camera, atmosphere
#include "glad/glad.h"            // OpenGL loader & GL types
#include <stdio.h>                // FILE, printf, fprintf, fopen
#include <stdlib.h>               // malloc, calloc, realloc, free, exit
#include <string.h>               // memcpy, memset, strcmp, strncpy

extern int textureDecode(texture* texture, FILE* file, int* hdr);

// -- textures

void textureFilter(texture* tex, int mip) {
    glBindTexture(GL_TEXTURE_2D, tex->tex);

    // set the texture filtering options
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glTexParameteri(
        GL_TEXTURE_2D,
        GL_TEXTURE_MIN_FILTER,
        mip ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR
    );
    GL_ERR("texture filter");
}

void textureColor(texture* tex, int srgb) {
    glBindTexture(GL_TEXTURE_2D, tex->tex);

    // set the color format filtering options
    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        srgb ? GL_SRGB8_ALPHA8 : GL_RGBA,
        tex->width,
        tex->height,
        0,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        tex->data
    );

    glGenerateMipmap(GL_TEXTURE_2D);

    GL_ERR("texture color");
}

void texturePrint(void* dat) {
    texture* tex = (texture*)dat;
    printf("Texture (width: %d, height: %d)", tex->width, tex->height);
}

// generates an OpenGL texture for a texture
void generateGLTextures(texture* tex, int hdr) {
    // generate and bind texture
    glGenTextures(
        1,
        &tex->tex
    );
    GL_ERR("texture generation");
    glBindTexture(
        GL_TEXTURE_2D,
        tex->tex
    );
    GL_ERR("texture generation binding");

    // set the texture wrapping/filtering options
    glTexParameteri(
        GL_TEXTURE_2D,
        GL_TEXTURE_WRAP_S,
        GL_REPEAT
    );
    glTexParameteri(
        GL_TEXTURE_2D,
        GL_TEXTURE_WRAP_T,
        GL_REPEAT
    );
    glTexParameteri(
        GL_TEXTURE_2D,
        GL_TEXTURE_MIN_FILTER,
        GL_LINEAR_MIPMAP_LINEAR
    );
    glTexParameteri(
        GL_TEXTURE_2D,
        GL_TEXTURE_MAG_FILTER,
        GL_LINEAR
    );
    GL_ERR("texture parameters")

    // assign texture
    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        hdr ? GL_RGB32F : GL_RGBA8,
        tex->width,
        tex->height,
        0,
        hdr ? GL_RGB : GL_RGBA,
        hdr ? GL_FLOAT : GL_UNSIGNED_BYTE,
        tex->data
    );

    // generate mip maps
    glGenerateMipmap(GL_TEXTURE_2D);
    GL_ERR("mip map generation");
}

// destroys the OpenGL texture for this texture
void destroyGLTextures(texture* tex) {
    glDeleteTextures(
        1,
        &tex->tex
    );
}

void* texture_import(FILE* file) {
    // initialize texture
    texture* new_texture = xmalloc(sizeof(texture));
    memset(new_texture, 0, sizeof(texture));

    // load texture
    int hdr = 0;
    if(!textureDecode(new_texture, file, &hdr)) {
        eventLog(ERROR, IO, "Couldn't parse texture");
        free(new_texture);
        return NULL;
    }

    // generate OpenGL texture
    generateGLTextures(new_texture, hdr);

    return new_texture;
}

void texture_free(void* dat) {
    if(!dat) return;

    // free OpenGL texture
    destroyGLTextures(dat);

    free(((texture*)dat)->data);
    free(dat);
}

// texture handler implementations
DATA_TABLE_IMPL(texture)
