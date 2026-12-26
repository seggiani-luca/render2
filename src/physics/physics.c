#include "data/mesh/mesh.h"                  // mesh, meshSubmesh, mesh...
#include "exception/exception.h"             // xmalloc
#include "math/math.h"                       // mat4
#include "physics/collision/collision.h"     // collisionEventsReset
#include "physics/integration/integration.h" // entityIntegrationPrecom...
#include "physics/physics.h"                 // physicsEntity, physicsScene, physics
#include "physics/solver/solver.h"           // physicsEntity, collisio...
#include "render/render.h"                   // REN_MESH_NAME
#include "scene/entity/entity.h"             // fieldGet, colliderField
#include "scene/scene.h"                     // scene, sceneDirt
#include "spatial/spatial.h"                 // spatialNext, DIRT_MOVE
#include <stdio.h>                           // NULL, printf
#include <stdlib.h>                          // free

// -- simulation

void physics(scene* scn) {
    if(!scn) return;

    physicsScene* phs = &scn->physics;

    // get an iterator on all entities in the physics phase
    spatialIter iter = spatialAll(&phs->index);
    physicsEntity* cur = NULL;

    // step 1: integrate forces in velocities
	printf("Step 1: integrating forces\n");
    while(spatialNext(&iter, (void**)&cur)) {
        gravityApply(cur);
        velocityIntegrationDo(cur);
    }

    // step 2: get all collisions   
	printf("Step 2: detecting collisions\n");
    collisionEventsReset(&phs->collisionEvents);
    while(spatialNext(&iter, (void**)&cur)) {
        entityCollisionDo(&phs->index, &phs->collisionEvents, cur);
    }
	printf("\tDetected %lu collisions\n", phs->collisionEvents.top);

    // step 3: resolve collision events into manifolds
	printf("Step 3: resolving collisions into manifolds\n");
    collisionEvent* ev;
    while((ev = collisionEventPoll(&phs->collisionEvents))) {
        collisionStateUpdate(ev, phs->collisionMap, &phs->index);
    }
	printf("\t%lu manifolds before purge\n", phs->collisionMap->collisionCount);
	collisionStatePurge(phs->collisionMap, &phs->index);
	printf("\t%lu manifolds after purge\n", phs->collisionMap->collisionCount);

    // step 4: resolve collision manifolds
	printf("Step 4: resolving collision manifolds\n");
    collisionsResolve(phs->collisionMap, &phs->index);

    // step 5: integrate velocities in positions
	printf("Step 5: integrating velocities\n");
    while(spatialNext(&iter, (void**)&cur)) {
        positionIntegrationDo(cur);
    }

    // step 6: transfer physics state in scene
	printf("Step 6: updating scene\n\n");
    while(spatialNext(&iter, (void**)&cur)) {
        // only for dynamics
        if(!cur->rigidbody) continue;

        // translate and orient
        cur->transformField->position = rigidBodyOrigin(cur->rigidbody);
        cur->transformField->rotation = cur->rigidbody->orientation;

        // signal movement
        sceneDirt(cur->id, DIRT_MOVE);
    }
}

// -- spatial index

void* physicsFilter(
    scene* scn __attribute__((unused)),
    entity* ent,
    void* ctx __attribute((unused))
) {
    // get transform
    field* transformF = fieldGet(ent, PHS_TRANSFORM_NAME);
    if(!transformF) return NULL;

    // get world position
    mat4 transform = worldPosition(ent, 1);

    // get rigid body, collider and mesh
    rigidBodyField* rbF = (rigidBodyField*)fieldGet(ent, PHS_RIGID_BODY_NAME);
    colliderField* colF = (colliderField*)fieldGet(ent, PHS_COLLIDER_NAME);
    meshField* meshF = (meshField*)fieldGet(ent, REN_MESH_NAME);

    // check collider (rigid body can be NULL, kinematic)
    if(!colF) return NULL;

    // check mesh
    mesh* msh = meshF && meshF->ref ? meshF->ref->data : NULL;
    if(!msh) return NULL;
    
    // get submesh
    meshSubmesh* sm = meshSubmeshGet(msh, meshF->submesh);
    if(!sm) return NULL;

    // create entity
    physicsEntity* pent = xmalloc(sizeof(physicsEntity));
    pent->id = ent->id;
    pent->transformField = &((transformField*)transformF)->val;
    pent->transform = transform;
    pent->rigidbody = rbF ? &rbF->val : NULL;
    pent->collider = &colF->val;

    // create collision and bounds
    entityCollisionPrecompute(pent, sm);

    // create integration properties
    entityIntegrationPrecompute(pent, sm, pent->collider->shape);

    return pent;
}

void physicsFree(void* ent, void* ctx __attribute__((unused)) ) {
    free(ent);
}

void physicsPrint(
    scene* scn __attribute__((unused)),
    void* ent,
    void* ctx __attribute__((unused))
) {
    physicsEntity* pent = ent;
    
    printf("Rigid Body: %p\n", (void*)pent->rigidbody);
    printf("Collider: %p\n", (void*)pent->collider);
}

aabb physicsBounds(
    scene* scn __attribute__((unused)),
    void* ent,
    void* ctx __attribute__((unused))
) {
    physicsEntity* pent = ent;
    
    return pent->collider->global;
}

// physics spatial callabacks 
spatialCallbacks physicsSpatialCbacks = {
    .filter = physicsFilter,
    .free = physicsFree,
    .print = physicsPrint,
    .bounds = physicsBounds,
    .ctx = NULL 
};

void physicsSceneNew(scene* scn) {
    // work on physics scene
    if(!scn) return;
    physicsScene* phs = &scn->physics;

    // create spatial index 
    phs->index = spatialIndexNew(&physicsSpatialCbacks);

    // reset collision buffer
    phs->collisionEvents.buf = NULL;
    phs->collisionEvents.top = 0;    
    phs->collisionEvents.capacity = 0;

    // create collision map
    phs->collisionMap = collisionMapNew();
}

void physicsSceneUpdate(scene* scn) {
    // work on physics scene
    if(!scn) return;
    physicsScene* phs = &scn->physics;

    // update spatial index 
    spatialIndexUpdate(scn, &phs->index);
}

void physicsSceneReset(scene* scn) {
    // work on physics scene
    if(!scn) return;
    physicsScene* phs = &scn->physics;

    // reset spatial index 
    spatialIndexReset(&phs->index);

    // reset collision buffer
    collisionEventsReset(&phs->collisionEvents);

    // reset collision map
    collisionMapReset(phs->collisionMap);
}

void physicsSceneFree(scene* scn) {
    // work on physics scene
    if(!scn) return;
    physicsScene* phs = &scn->physics;

    // free spatial index 
    spatialIndexFree(&phs->index);

    // free collision buffer
    collisionEventsFree(&phs->collisionEvents);

    // free collision map
    collisionMapFree(phs->collisionMap);    
}

void physicsScenePrint(scene* scn) {
    // work on physics scene
    if(!scn) return;
    physicsScene* phs = &scn->physics;

    // print spatial index 
    spatialIndexPrint(&phs->index);
}
