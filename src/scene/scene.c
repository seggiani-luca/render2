#include "data/data.h"              // dataRef, dataTable, dataImport
#include "data/material/material.h" // material, blendMode, materialTable
#include "data/mesh/mesh.h"         // mesh, meshSubmesh, meshSurface
#include "exception/exception.h"    // eventLog, throw, xmalloc
#include "physics/physics.h"        // physicsEntity, physicsScene, physics
#include "render/render.h"          // renderScene, camera, atmosphere
#include "scene/entity/entity.h"    // entity, field, fieldVtable, hierarchy
#include "scene/scene.h"            // scene, sceneIter, sceneBirth
#include "script/script.h"          // scriptScene, scriptEntity, scripts
#include "spatial/spatial.h"        // aabb, spatialBvh, spatialIndex, dirt
#include <stdint.h>                 // uint32_t, uintptr_t
#include <stdlib.h>                 // malloc, calloc, realloc, free, exit
#include <string.h>                 // memcpy, memset, strcmp, strncpy

// -- scenes

extern mapEntry entityMap[];

scene* sceneNew(const char* name) {
    if(*name == '\0') return NULL;

    // allocate scene
    scene* s = xmalloc(sizeof(scene));

    // copy name and clear root
    strncpy(s->name, name, ENT_NAME_SIZ);
    s->name[ENT_NAME_SIZ - 1] = '\0';

    // setup root
    strcpy(s->root.name, ROOT_NAME);
    s->root.root = NULL;
    s->root.fieldCount = 0;
    s->root.parent = s->root.child = s->root.peer = NULL;
    s->root.childCount = 0;
    s->root.id = 0;

    // reserve ID 0
    entityMap[0].generation = 0;
    entityMap[0].ent = &s->root;

    // initialize views
    scriptSceneNew(s);
    renderSceneNew(s);
    physicsSceneNew(s);

    // initialize dirt buffers
    s->reborn = 1;
    s->dirty = 0;
    s->dirtReadBuf = (dirtEventBuffer){0};
    s->dirtWriteBuf = (dirtEventBuffer){0};

    return s;
}

void sceneReset(scene* s) {
    if(!s) return;
    
    // reset views
    scriptSceneReset(s);
    renderSceneReset(s);
    physicsSceneReset(s);

    // reset dirt buffers
    dirtEventsReset(s);
    s->dirty = 0;

    s->reborn = 1;
}

void sceneBirth(scene* s) {
    if(!s) return;
    if(!s->reborn) return;

    // prepare for script start 
    scriptSceneUpdate(s);

    // force update of spatial structures
    sceneIter iter = scIterGet(s);
    do {
        entity* cur = iter.cur;
        dirtEventAdd(s, cur->id, DIRT_CREATE);
    } while(scIterNext(&iter));

    // initialize event buffers
    dirtEventsSwap(s);
    s->reborn = 0;
    s->dirty = s->dirtReadBuf.top > 0;
}

// dirt all descendants of an entity
static void dirtDescendants(entity* ent, dirtEventType type) {
    entity* cur = ent->child;
    while(cur) {
        dirtEventAdd(ownerScene(ent), cur->id, type);
        dirtDescendants(cur, type);
        cur = cur->peer;
    }
}

void sceneDirt(uint32_t entId, dirtEventType type) {
    entity* ent = entityFromId(entId);
    if(!ent) return;

    // get owner
    scene* scn = ownerScene(ent);
    if(!scn) return;

    // record event in write buffer (swapped in at cleanScene)
    dirtEventAdd(scn, ent->id, type);

    // on moves, propagate down
    if(type == DIRT_MOVE || type == DIRT_DELETE)
        dirtDescendants(ent, type);
}

void sceneClean(scene* s) {
    dirtEventsSwap(s);
    s->dirty = s->dirtReadBuf.top > 0;
}

void defaultSceneInit(scene* s) {
    if(!s) return;

    // default camera
    childAppend(&s->root, cameraEntityNew("Camera"));
    
    // default sun 
    childAppend(&s->root, sunEntityNew("Sun"));
    
    // default entity
    entity* ent = renderableEntityNew("Entity");

    // set default mesh
    meshField* mesh = (meshField*)fieldGet(ent, REN_MESH_NAME);
    mesh->ref = meshImport(DEF_MESH);
    if(!mesh->ref) {
        eventLog(FATAL, IO, "Couldn't load default mesh");
        exit(0);
    }

    // set default material
    materialField* material = (materialField*)fieldGet(ent, REN_MATERIAL_NAME);
    dataRef* materialRef = materialImport(DEF_MATERIAL);
    if(!materialRef) {
        eventLog(FATAL, IO, "Couldn't load default material");
        exit(0);
    }
    materialBlockSet(&material->block, 0, materialRef);

    childAppend(&s->root, ent);
}

void sceneFree(scene* s) {
    if(!s) return;

    // free views
    renderSceneFree(s);
    physicsSceneFree(s);
    scriptSceneFree(s);

    // free dirt buffer
    dirtEventsFree(s);

    // free scene
    entityChildrenFree(&s->root);
    free(s);
}

sceneIter scIterGet(scene* s) {
    return (sceneIter){
        &s->root, 0
    };
}

entity* scIterNext(sceneIter* it) {
    if(!it->cur) return NULL;

    // first check children
    if(it->cur->child) {
        it->depth++;
        it->cur = it->cur->child;
        return it->cur;
    }

    // climb to first parent with peers
    while(it->cur && !it->cur->peer) {
        it->depth--;
        it->cur = it->cur->parent;
    }

    // return NULL when root reached
    if(!it->cur) return NULL;

    // go to peer
    it->cur = it->cur->peer;
    return it->cur;
}
