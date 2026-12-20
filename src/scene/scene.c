#include "scene.h"
#include "entity/entity.h"
#include "../render/render.h"
#include "../exception/exception.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// -- scenes

extern mapEntry entityMap[];

scene* newScene(const char* name) {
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
    newScriptScene(s);
    newRenderScene(s);
    newPhysicsScene(s);

    // initialize dirt buffers
    s->reborn = 1;
    s->dirty = 0;
    s->dirtReadBuf = (dirtEventBuffer){0};
    s->dirtWriteBuf = (dirtEventBuffer){0};

    return s;
}

void resetScene(scene* s) {
    if(!s) return;
    
    // reset views
    resetScriptScene(s);
    resetRenderScene(s);
    resetPhysicsScene(s);

    // reset dirt buffers
    resetDirtEvents(s);
    s->dirty = 0;

    s->reborn = 1;
}

void birthScene(scene* s) {
    if(!s) return;
    if(!s->reborn) return;

    // prepare for script start 
    updateScriptScene(s);

    // force update of spatial structures
    sceneIter iter = getScIter(s);
    do {
        entity* cur = iter.cur;
        addDirtEvent(s, cur->id, DIRT_CREATE);
    } while(scIterNext(&iter));

    // initialize event buffers
    swapDirtEvents(s);
    s->reborn = 0;
    s->dirty = s->dirtReadBuf.top > 0;
}

// dirt all descendants of an entity
static void dirtDescendants(entity* ent, dirtEventType type) {
    entity* cur = ent->child;
    while(cur) {
        addDirtEvent(ownerScene(ent), cur->id, type);
        dirtDescendants(cur, type);
        cur = cur->peer;
    }
}

void dirtScene(uint32_t entId, dirtEventType type) {
    entity* ent = entityFromId(entId);
    if(!ent) return;

    // get owner
    scene* scn = ownerScene(ent);
    if(!scn) return;

    // record event in write buffer (swapped in at cleanScene)
    addDirtEvent(scn, ent->id, type);

    // on moves, propagate down
    if(type == DIRT_MOVE || type == DIRT_DELETE)
        dirtDescendants(ent, type);
}

void cleanScene(scene* s) {
    swapDirtEvents(s);
    s->dirty = s->dirtReadBuf.top > 0;
}

void initDefaultScene(scene* s) {
    if(!s) return;

    // default camera
    appendChild(&s->root, newCameraEntity("Camera"));
    
    // default sun 
    appendChild(&s->root, newSunEntity("Sun"));
    
    // default entity
    entity* ent = newRenderableEntity("Entity");

    // set default mesh
    meshField* mesh = (meshField*)getField(ent, REN_MESH_NAME);
    mesh->ref = meshImport(DEF_MESH);
    if(!mesh->ref) {
        logEvent(FATAL, IO, "Couldn't load default mesh");
        exit(0);
    }

    // set default material
    materialField* material = (materialField*)getField(ent, REN_MATERIAL_NAME);
    dataRef* materialRef = materialImport(DEF_MATERIAL);
    if(!materialRef) {
        logEvent(FATAL, IO, "Couldn't load default material");
        exit(0);
    }
    materialBlockSet(&material->block, 0, materialRef);

    appendChild(&s->root, ent);
}

void freeScene(scene* s) {
    if(!s) return;

    // free views
    freeRenderScene(s);
    freePhysicsScene(s);
    freeScriptScene(s);

    // free dirt buffer
    freeDirtEvents(s);

    // free scene
    freeEntityChildren(&s->root);
    free(s);
}

sceneIter getScIter(scene* s) {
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
