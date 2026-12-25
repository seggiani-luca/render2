#ifndef SCENE_H
#define SCENE_H

#include "physics/physics.h"     // physicsEntity, physicsScene, physics
#include "render/render.h"       // renderScene, camera, atmosphere
#include "scene/entity/entity.h" // entity, field, fieldVtable, hierarchy
#include "script/script.h"       // scriptScene, scriptEntity, scripts
#include "spatial/spatial.h"     // aabb, spatialBvh, spatialIndex, dirt
#include <stddef.h>              // size_t, NULL, offsetof
#include <stdint.h>              // uint32_t, uintptr_t

// macro for getting owner by member
#define container_of(ptr, type, member) \
    ((type *)((char *)(ptr) - offsetof(type, member)))

// -- scenes

// default entity mesh
#define DEF_MESH "dat/model/sphere.obj"

// default entity material 
#define DEF_MATERIAL "dat/material/default.mtl"

// name of root entity
#define ROOT_NAME "Root"

// name of self entity
#define SELF_NAME "self"

// a scene is just an entity hierarchy
struct scene {
    // scene name
    char name[ENT_NAME_SIZ];

    // root of scene hierarchy
    entity root;

    // script state
    scriptScene script;
    
    // rendering state
    renderScene render;
    
    // physics state
    physicsScene physics;

    // should the scene be initialized?
    int reborn;

    // is scene dirty? 
    int dirty;

    // dirt event read buffer
    dirtEventBuffer dirtReadBuf;
    
    // dirt event write buffer
    dirtEventBuffer dirtWriteBuf;
};
typedef struct scene scene;

// creates a new scene
scene* sceneNew(const char* name);

// dirties up a scene, notifies of a change
// a DIRT_DELETE should eventually delete later
void sceneDirt(uint32_t entId, dirtEventType type);

// cleans a scene 
void sceneClean(scene* s);

// initializes new scene with default entities 
void defaultSceneInit(scene* s);

// resets a scene
void sceneReset(scene* s);

// called to initialize a scene which was just reborn
void sceneBirth(scene* s);

// frees a scene
void sceneFree(scene* s);

// scene iterator
typedef struct {
    // current entity
    entity* cur;

    // current depth in scene hierarchy
    int depth;
} sceneIter;

// gets a scene iterator for a scene
sceneIter scIterGet(scene* s);

// advances a scene iterator
entity* scIterNext(sceneIter* it);

#endif
