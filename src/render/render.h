#ifndef RENDER_H
#define RENDER_H

#include "data/data.h"       // dataRef, dataTable, dataImport
#include "data/mesh/mesh.h"  // mesh, meshSubmesh, meshSurface
#include "math/math.h"       // float3, mat4, quat, transform
#include "spatial/spatial.h" // aabb, spatialBvh, spatialIndex, dirt
#include "glad/glad.h"       // OpenGL loader & GL types
#include "window/window.h"   // window, winRenderCallback, winUpdate
#include <stdio.h>           // FILE, printf, fprintf, fopen

// -- constants

// main window size
#define MAIN_WIDTH  800
#define MAIN_HEIGHT 600

// rendering transform name
#define REN_TRANSFORM_NAME "Transform"

// rendering mesh name
#define REN_MESH_NAME "Mesh"

// rendering material name
#define REN_MATERIAL_NAME "Material"

// rendering camera name
#define REN_CAMERA_NAME "Camera"

// rendering atmosphere name
#define REN_ATMOSPHERE_NAME "Atmosphere"

// paths for sky shaders
#define SKY_VERT_PATH "dat/shader/internal/sky_vert.glsl"
#define SKY_FRAG_PATH "dat/shader/internal/sky_frag.glsl"

// paths for shadow mapper shaders 
#define SHADOW_VERT_PATH "dat/shader/internal/shadow_vert.glsl"
#define SHADOW_FRAG_PATH "dat/shader/internal/shadow_frag.glsl"

// shadow map resolution
#define SHADOW_MAP_RESOLUTION 4096 

// -- rendering

// macro for OpenGL errors
#define GL_ERR(func)                                        \
    {                                                       \
        GLenum err = glGetError();                          \
        if(err != GL_NO_ERROR)                              \
            printf("OpenGL error 0x%x at %s\n", err, func); \
    }

// forward declaration of scene 
typedef struct scene scene;

// forward declaration of material block 
typedef struct materialBlock materialBlock;

// gets a callback object for scene rendering 
winRenderCallback renderCallbackMake(scene* scn);

// -- objects

// vertical gauge (resolution) of camera film, in mm
#define CAMERA_GAUGE 24.0f

// definition of camera 
typedef struct {
    // camera focal length in mm
    float focalLength;

    // camera sensor ISO sensitivity
    float iso;

    // camera exposure time, in ms 
    float shutterSpeed;

    // camera aperture f-number
    float aperture;

    // camera near clipping plane
    float nearPlane;

    // camera far clipping plane
    float farPlane;
} camera;

// gets camera field of view from parameters
float cameraFovGet(camera* cam);

// gets camera exposure from parameters
float cameraExposureGet(camera* cam);

// definition of atmosphere 
typedef struct {
    // ambient color
    color ambient;

    // ambient cubemap
    dataRef* ambientMap;

    // sun color
    color sun;

    // background color
    color background;

    // fog color
    color fogColor;

    // fog density
    float fogDensity;

    // background cubemap 
    dataRef* backgroundMap;
} atmosphere;

// -- views 

// an entity, which can be rendered to screen
struct renderEntity {
    // entity transformation
    mat4 transform;

    // submesh to render
    meshSubmesh* sm;

    // material block of submesh
    materialBlock* block;   
};
typedef struct renderEntity renderEntity;

// a rendering view of a scene
typedef struct {
    // scene camera
    struct {
        // camera field
        camera* info;

        // camera transform
        mat4 transform;
    } camera;

    // scene atmosphere
    struct {
        // atmosphere field
        atmosphere* info;

        // atmosphere transform
        mat4 transform;
    } atmosphere;

    // opaque spatial index 
    spatialIndex opaque;
    
    // transparent spatial index 
    spatialIndex transparent;
} renderScene;

// creates rendering view of a scene
void renderSceneNew(scene* scn);

// updates rendering view of a scene
void renderSceneUpdate(scene* scn);

// resets rendering view of a scene
void renderSceneReset(scene* scn);

// frees rendering view of a scene
void renderSceneFree(scene* scn);

// prints rendering view of a scene
void renderScenePrint(scene* scn);

#endif
