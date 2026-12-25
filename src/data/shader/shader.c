#include "data/data.h"            // dataRef, dataTable, dataImport
#include "data/shader/shader.h"   // shader, uniformSend, shaderTable
#include "data/texture/texture.h" // texture, textureTable, textureFilter
#include "exception/exception.h"  // eventLog, throw, xmalloc
#include "parse/parse.h"          // bufferSlurp, whitespaceEat, stringRead
#include "render/render.h"        // renderScene, camera, atmosphere
#include "glad/glad.h"            // OpenGL loader & GL types
#include <stdio.h>                // FILE, printf, fprintf, fopen
#include <stdlib.h>               // malloc, calloc, realloc, free, exit
#include <string.h>               // memcpy, memset, strcmp, strncpy

// reads a shader file
char* readShader(const char* path) {
    // open shader
    FILE* shaderFile = fopen(path, "r");
    if(shaderFile == NULL) return NULL;

    // load buffer
    char* buf = bufferSlurpPreprocess(shaderFile);
    if(!buf) return NULL;

    // close file
    fclose(shaderFile);

    return buf;
}

// compiles a vert and a frag shader into a program and returns it
GLuint compileShaders(const char* vertShader, const char* fragShader) {
    GLint success = 1;

    // compile vertex shader
    GLuint vert = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(
        vert,
        1,
        &vertShader,
        NULL
    );
    GL_ERR("vert source");

    glCompileShader(vert);
    GL_COMPILE_ERR(vert);
    GL_ERR("vert compilation");

    // compile fragment shader
    GLuint frag = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(
        frag,
        1,
        &fragShader,
        NULL
    );
    GL_ERR("frag source");

    glCompileShader(frag);
    GL_COMPILE_ERR(frag);
    GL_ERR("frag compilation");

    // create program
    GLuint program = glCreateProgram();

    // attach vertex shader
    glAttachShader(
        program,
        vert
    );
    GL_ERR("vert attach");

    // attach fragment shader
    glAttachShader(
        program,
        frag
    );
    GL_ERR("frag attach");

    // link program
    glLinkProgram(program);
    GL_LINK_ERR(program);
    GL_ERR("program linking");

    // delete shaders
    glDeleteShader(vert);
    glDeleteShader(frag);

    return program;
}

void shaderPrint(void* dat) {
    shader* shd = (shader*)dat;
    printf("Shader %d\n", shd->program);
}

// precalculates uniform locations for shader programs
void getUniformLocations(shader* shd) {
    // go through all uniforms
    for(int i = 0; i < NUM_UNIFORMS; i++) {
        // find location
        shd->uniformLocations[i] 
            = glGetUniformLocation(shd->program, uniformInfos[i].name);
        GL_ERR(uniformInfos[i].name);
    }
}

// current texture unit
static GLenum texUnit = 0;

void texUnitReset() {
    texUnit = 0;
}

void uniformSend(shader* shd, shaderUniform uniform, const void* data) {
    // get location 
    GLint location = shd->uniformLocations[uniform];

    // send based on uniform type
    switch(uniformInfos[uniform].type) {
        case UNIFORM_1I:
            glUniform1i(location, *(const GLint*)data);
            break;

        case UNIFORM_1F:
            glUniform1f(location, *(const GLfloat*)data);
            break;

        case UNIFORM_3FV:
            glUniform3fv(location, 1, data);
            break;

        case UNIFORM_MAT4:
            glUniformMatrix4fv(location, 1, GL_FALSE, data);
            break;

        case UNIFORM_TEX: {
            // set auxilliary flag, signaling if texture is present
            int present = data != NULL;
            shaderUniform auxil = uniformInfos[uniform].auxil;
            if(auxil) uniformSend(shd, auxil, &present);
            if(!data) break;

            // set texture
            glActiveTexture(GL_TEXTURE0 + texUnit);
            glBindTexture(GL_TEXTURE_2D, ((texture*)data)->tex);
            glUniform1i(location, texUnit);

            texUnit++;
            break;
        }

        case UNIFORM_TEX_RAW: {
            glActiveTexture(GL_TEXTURE0 + texUnit);
            glBindTexture(GL_TEXTURE_2D, *(const GLuint*)data);
            glUniform1i(location, texUnit);

            texUnit++;
            break;
        }
    }

    GL_ERR(uniformInfos[uniform].name);
}

void shader_free(shader* shd) {
    if(shd == NULL) return;

    // free OpenGL program
    glDeleteProgram(shd->program);

    free(shd);
}

// shader handler implementations
dataTable shaderTable = {
    .root = NULL,
    .print = (void (*)(void*))shaderPrint,
    .import = NULL,
    .free = (void (*)(void*))shader_free
};

// custom shader importer
dataRef* shaderImport(const char* vert, const char* frag) {
    // make composite path
    char path[DAT_PATH_SIZ];
    snprintf(path, DAT_PATH_SIZ, "%s,%s", vert, frag);

    // query table by paths
    dataRef* ref = shaderTable.root;
    while(ref) {
        // return if found
        if(strcmp(ref->path, path) == 0) {
            ref->refCount++;
            return ref;
        }

        ref = ref->next;
    }

    // initialize buffers
    char* vert_shader = readShader(vert);
    if(!vert_shader) eventLog(ERROR, IO, 
        "Couldn't open vert shader file at \"%s\"", vert);
    
    char* frag_shader = readShader(frag);
    if(!frag_shader) eventLog(ERROR, IO,
        "Couldn't open frag shader file at \"%s\"", frag);

    // return NULL on failure
    if(!vert_shader || !frag_shader) {
        free(vert_shader);
        free(frag_shader);
        return NULL;
    }

    // compile shader
    GLuint program = compileShaders(
        vert_shader,
        frag_shader
    );
    if(!program) {
        eventLog(ERROR, GLSL, "Couldn't compile shader");
        free(vert_shader);
        free(frag_shader);
        return NULL;
    }

    // free buffers
    free(vert_shader);
    free(frag_shader);
    
    // create new shader
    shader* new_shader = xmalloc(sizeof(shader));
    memset(new_shader, 0, sizeof(shader));
    new_shader->program = program;

    // get uniform locations
    getUniformLocations(new_shader);

    // walk table to end
    dataRef** cur = &shaderTable.root;
    while(*cur) cur = &(*cur)->next;
    
    // allocate entry
    dataRef* newRef = xmalloc(sizeof(dataRef));

    // insert in table
    newRef->next = NULL;
    *cur = newRef;

    // copy data
    strncpy(newRef->path, path, DAT_PATH_SIZ);
    newRef->path[DAT_PATH_SIZ - 1] = '\0';
    newRef->refCount = 1;
    newRef->data = new_shader;

    // return data
    return newRef;
}

void shaderFree(void* dat) {
    dataFree(dat, &shaderTable);
}

void shaderPathSplit(char* path, char** vert, char** frag) {
    // find comma
    char* comma = strchr(path, ',');
    if (!comma) {
        *frag = *vert = NULL;
        return;
    }

    // return strings
    *comma = '\0';
    *vert = path;
    *frag = comma + 1;
}
