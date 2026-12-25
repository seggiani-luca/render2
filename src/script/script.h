#ifndef SCRIPT_H
#define SCRIPT_H

#include "data/mesh/mesh.h"              // meshSubmesh
#include "math/math.h"                   // mat4
#include "physics/collision/collision.h" // collider
#include "spatial/spatial.h"             // spatialIndex
#include <stddef.h>                      // size_t
#include <stdint.h>                      // uint32_t

// setup for the Scheme execution engine
#define USE_CUSTOM_NATIVE_ENTRIES
#define USE_CUSTOM_TYPES

// custom special forms 
#define NUM_CUSTOM_NATIVE_ENTRIES 39

// custom value types
typedef enum {
    VAL_ENTITY
} customValueType;

// forward declaration of scene and entity 
typedef struct scene scene;
typedef struct entity entity;

// -- constants

// start hook
#define START_HOOK "start"

// update hook
#define UPDATE_HOOK "update"

// script hook keys
#define DELTA_TIME_KEY "delta-time"

// -- execution

// executes scripts on a scene
void scripts(scene* scn, const char* hook, float deltaTime);

// forward declaration of script field
typedef struct scriptField scriptField;

// executes a single script's start on an entity,
// needed to jumpstart scripts from editor
void scriptForceStart(entity* ent, scriptField* field);

// -- views 

// maximum number of scripts an entity can hold
#define ENT_SCRIPTS_SIZE_STEP 16

// forward declaration of script
typedef struct script script;

// an entity, which can be executed 
struct scriptEntity {   
    // entity id    
    uint32_t id;

    // list of entity scripts
    script** scripts;

    // number of entity scripts
    size_t count;

    // capacity for entity scripts
    size_t capacity;

    // entity transformation
    mat4 transform;

    // collider of entity
    collider* col;

    // mesh to base collider on
    meshSubmesh* sm;
};
typedef struct scriptEntity scriptEntity;

// an execution view of a scene
typedef struct {
    // execution index
    spatialIndex index;
} scriptScene;

// creates execution view of a scene
void scriptSceneNew(scene* scn);

// updates execution view of a scene
void scriptSceneUpdate(scene* scn);

// resets execution view of a scene
void scriptSceneReset(scene* scn);

// frees execution view of a scene
void scriptSceneFree(scene* scn);

// prints execution view of a scene
void scriptScenePrint(scene* scn);

#endif
