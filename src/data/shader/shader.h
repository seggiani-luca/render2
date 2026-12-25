#ifndef DATA_SHADER_H
#define DATA_SHADER_H

// ignore C99 designators warning
#ifdef __clang__
#pragma clang diagnostic ignored "-Wc99-designator"
#endif

#include "data/data.h"           // dataRef, dataTable, dataImport
#include "exception/exception.h" // eventLog, throw, xmalloc
#include "glad/glad.h"           // OpenGL loader & GL types
#include <string.h>              // memcpy, memset, strcmp, strncpy

// -- logging

// compilation log size
#define SHADER_LOG 1024

// macro for OpenGL shader compilation errors
#define GL_COMPILE_ERR(shader)                                                    \
        glGetShaderiv(                                                            \
            shader,                                                               \
            GL_COMPILE_STATUS,                                                    \
            &success                                                              \
        );                                                                        \
        if(!success) {                                                            \
            char infoLog[SHADER_LOG];                                             \
            glGetShaderInfoLog(                                                   \
                shader,                                                           \
                SHADER_LOG,                                                       \
                NULL,                                                             \
                infoLog                                                           \
            );                                                                    \
            infoLog[strlen(infoLog) - 1] = '\0';                                  \
            eventLog(ERROR, GLSL, "%s compilation failed: %s", #shader, infoLog); \
            return 0;                                                             \
        }                                                                         \

// macro for OpenGL shader linking errors
#define GL_LINK_ERR(program)                                                   \
        glGetProgramiv(                                                        \
            program,                                                           \
            GL_LINK_STATUS,                                                    \
            &success                                                           \
        );                                                                     \
        if(!success) {                                                         \
            char infoLog[SHADER_LOG];                                          \
            glGetProgramInfoLog(                                               \
                program,                                                       \
                SHADER_LOG,                                                    \
                NULL,                                                          \
                infoLog                                                        \
            );                                                                 \
            infoLog[strlen(infoLog) - 1] = '\0';                               \
            eventLog(ERROR, GLSL, "%s linking failed: %s", #program, infoLog); \
            return 0;                                                          \
        }                                                                      \

// -- uniforms

// shader uniforms
typedef enum {
    // transform matrices 
    MODEL,
    VIEW,
    PROJECTION,
    LIGHT,

    // shadow map
    SHADOW,

    // exposure
    EXPOSURE,

    // fog
    FOG_COLOR,
    FOG_DENSITY,

    // camera info
    CAMERA_POSITION,

    // sun info
    SUN_DIRECTION,
    SUN_COLOR,

    // atmosphere info
    AMBIENT_COLOR,
    AMBIENT_MAP,
    HAS_AMBIENT_MAP,
    
    // other info
    TIME,

    // material info
    OPACITY,
    ALBEDO_COLOR,
    ALBEDO_MAP,
    EMISSION,
    EMISSION_MAP,
    METALLIC,
    METALLIC_MAP,
    ROUGHNESS,
    ROUGHNESS_MAP,
    SUBSURFACE_COLOR,
    OCCLUSION_MAP,
    NORMAL_MAP,
    HAS_ALBEDO_MAP,
    HAS_EMISSION_MAP,
    HAS_METALLIC_MAP,
    HAS_ROUGHNESS_MAP,
    HAS_OCCLUSION_MAP,
    HAS_NORMAL_MAP,
} shaderUniform;

// number of shader uniforms
#define NUM_UNIFORMS (HAS_NORMAL_MAP + 1)

// types of shader uniforms
typedef enum {
    UNIFORM_1I,
    UNIFORM_1F,
    UNIFORM_3FV,
    UNIFORM_MAT4,
    UNIFORM_TEX,
    UNIFORM_TEX_RAW
} uniformType;

// shader uniform info 
typedef struct {
    // name of uniform
    const char* name;

    // auxiliary uniform (presence flag for textures)
    shaderUniform auxil;

    // type of uniform
    uniformType type;
} uniformInfo;

// shader uniform info for all uniforms
static const uniformInfo uniformInfos[NUM_UNIFORMS] = {
    [MODEL] = {
        .name = "uModel",
        .type = UNIFORM_MAT4
    },
    [VIEW] = {
        .name = "uView",
        .type = UNIFORM_MAT4
    },
    [PROJECTION] = {
        .name = "uProjection",
        .type = UNIFORM_MAT4
    },
    [LIGHT] = {
        .name = "uLight",
        .type = UNIFORM_MAT4
    },
    [SHADOW] = {
        .name = "uShadowMap",
        .type = UNIFORM_TEX_RAW 
    },
    [EXPOSURE] = {
        .name = "uExposure",
        .type = UNIFORM_1F
    },
    [FOG_COLOR] = {
        .name = "uFogColor",
        .type = UNIFORM_3FV
    },
    [FOG_DENSITY] = {
        .name = "uFogDensity",
        .type = UNIFORM_1F
    },
    [CAMERA_POSITION] = {
        .name = "uCameraPos",
        .type = UNIFORM_3FV
    },
    [SUN_DIRECTION] = {
        .name = "uSunDir",
        .type = UNIFORM_3FV
    },
    [SUN_COLOR] = {
        .name = "uSunCol",
        .type = UNIFORM_3FV
    },
    [AMBIENT_COLOR] = {
        .name = "uAmbientCol",
        .type = UNIFORM_3FV
    },
    [AMBIENT_MAP] = {
        .name = "uAmbientMap",
        .auxil = HAS_AMBIENT_MAP,
        .type = UNIFORM_TEX 
    },
    [HAS_AMBIENT_MAP] = {
        .name = "uHasAmbientMap",
        .type = UNIFORM_1I
    },
    [TIME] = {
        .name = "uTime",
        .type = UNIFORM_1F
    },
    [OPACITY] = {
        .name = "uOpacity",
        .type = UNIFORM_1F
    },
    [ALBEDO_COLOR] = {
        .name = "uAlbedoCol",
        .type = UNIFORM_3FV
    },
    [ALBEDO_MAP] = {
        .name = "uAlbedoMap",
        .auxil = HAS_ALBEDO_MAP,
        .type = UNIFORM_TEX 
    },
    [EMISSION] = {
        .name = "uEmission",
        .type = UNIFORM_1F
    },
    [EMISSION_MAP] = {
        .name = "uEmissionMap",
        .auxil = HAS_EMISSION_MAP,
        .type = UNIFORM_TEX
    },
    [METALLIC] = {
        .name = "uMetallic",
        .type = UNIFORM_3FV 
    },
    [METALLIC_MAP] = {
        .name = "uMetallicMap",
        .auxil = HAS_METALLIC_MAP,
        .type = UNIFORM_TEX
    },
    [ROUGHNESS] = {
        .name = "uRoughness",
        .type = UNIFORM_3FV 
    },
    [ROUGHNESS_MAP] = {
        .name = "uRoughnessMap",
        .auxil = HAS_ROUGHNESS_MAP,
        .type = UNIFORM_TEX 
    },
    [SUBSURFACE_COLOR] = {
        .name = "uSubsurfCol",
        .type = UNIFORM_3FV
    },
    [OCCLUSION_MAP] = {
        .name = "uOcclusionMap",
        .auxil = HAS_OCCLUSION_MAP,
        .type = UNIFORM_TEX,
    },
    [NORMAL_MAP] = {
        .name = "uNormalMap",
        .auxil = HAS_NORMAL_MAP,
        .type = UNIFORM_TEX,
    },
    [HAS_ALBEDO_MAP] = {
        .name = "uHasAlbedoMap",
        .type = UNIFORM_1I
    },
    [HAS_METALLIC_MAP] = {
        .name = "uHasMetallicMap",
        .type = UNIFORM_1I
    },
    [HAS_ROUGHNESS_MAP] = {
        .name = "uHasRoughnessMap",
        .type = UNIFORM_1I
    },
    [HAS_OCCLUSION_MAP] = {
        .name = "uHasOcclusionMap",
        .type = UNIFORM_1I
    },
    [HAS_NORMAL_MAP] = {
        .name = "uHasNormalMap",
        .type = UNIFORM_1I
    }
};

// shader data
typedef struct {
    GLuint program;
    GLint uniformLocations[NUM_UNIFORMS];
} shader;

// resets the texture units
void texUnitReset();

// sends an uniform to the GPU
void uniformSend(shader* shader, shaderUniform uniform, const void* data);

// -- shaders

// shader table
extern dataTable shaderTable;

// debug prints shaders
void shaderPrint(void* dat);

// shader handler declarations (can't use macro, diff. shaderImport signature)
dataRef* shaderImport(const char* vert, const char* frag);
void shaderFree(void* dat);

// splits a shader's path into vert and frag paths
void shaderPathSplit(char* path, char** vert, char** frag);

#endif
