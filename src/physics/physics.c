#include "physics.h"
#include "../scene/scene.h"
#include <math.h>
#include <strings.h>

// -- integration 

// integrate a physical entity
void doPhysicsEntity(physicsEntity* ent) {
	// get entity bounds
}

void physics(scene* scn) {
	if(!scn) return;

	physicsScene* phs = &scn->physics;

	// reset collision events
	resetCollisionEvents(&phs->collisions);

	// first get an iterator on all entities in the physics phase
	spatialIter iter = spatialAll(&phs->index);
	physicsEntity* cur = NULL;

	// get all collisions
	while(spatialNext(&iter, (void**)&cur)) {
		doEntityCollision(&phs->index, &phs->collisions, cur);
	}

	// DEBUG: get me some collisions
	collisionEvent* ev;
	while((ev = pollCollisionEvent(&phs->collisions))) {
		// print collision event
		printf("Collision between %p and %p\n",
			ev->a, ev->b
		);
		printf("Point: "); vecPrint3(ev->hit.point);
		printf(", Normal: "); vecPrint3(ev->hit.normal);
		printf(", Penetration: %f\n\n", ev->hit.penetration);
	}

	// update all entities in the physics phase
	while(spatialNext(&iter, (void**)&cur)) {
		doPhysicsEntity(cur);
	}
}

// -- spatial index

void* physicsFilter(
	scene* scn __attribute__((unused)),
	entity* ent,
	void* ctx __attribute((unused))
) {
	// get transform
    field* transformF = getField(ent, PHS_TRANSFORM_NAME);
	if(!transformF) return NULL;

	// get world position
    mat4 transform = worldPosition(ent, 1);

	// get rigid body, collider and mesh
    rigidBodyField* rbF = (rigidBodyField*)getField(ent, PHS_RIGID_BODY_NAME);
    colliderField* colF = (colliderField*)getField(ent, PHS_COLLIDER_NAME);
    meshField* meshF = (meshField*)getField(ent, REN_MESH_NAME);

	// check collider (rigid body can be NULL, kinematic)
    if(!colF) return NULL;

	// check mesh
    mesh* msh = meshF && meshF->ref ? meshF->ref->data : NULL;
    if(!msh) return NULL;
	
	// get submesh
    meshSubmesh* sm = getMeshSubmesh(msh, meshF->submesh);
    if(!sm) return NULL;

	// create entity
    physicsEntity* pent = xmalloc(sizeof(physicsEntity));
	pent->id = ent->id;
    pent->transform = transform;
	pent->rb = rbF ? &rbF->val : NULL;
	pent->col = &colF->val;

	// create collision and bounds
	precomputeEntityCollision(pent, sm);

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
    
    printf("Rigid Body: %p\n", (void*)pent->rb);
    printf("Collider: %p\n", (void*)pent->col);
}

aabb physicsBounds(
	scene* scn __attribute__((unused)),
	void* ent,
	void* ctx __attribute__((unused))
) {
    physicsEntity* pent = ent;
	
	return pent->bounds;
}

// physics spatial callabacks 
spatialCallbacks physicsSpatialCbacks = {
	.filter = physicsFilter,
	.free = physicsFree,
	.print = physicsPrint,
	.bounds = physicsBounds,
	.ctx = NULL 
};

void newPhysicsScene(scene* scn) {
	// work on physics scene
	if(!scn) return;
	physicsScene* phs = &scn->physics;

	// create spatial index 
	phs->index = newSpatialIndex(&physicsSpatialCbacks);

	// reset collision buffer
	phs->collisions.buf = NULL;
	phs->collisions.top = 0;	
	phs->collisions.capacity = 0;	
}

void updatePhysicsScene(scene* scn) {
	// work on physics scene
	if(!scn) return;
	physicsScene* phs = &scn->physics;

	// update spatial index 
	updateSpatialIndex(scn, &phs->index);
}

void resetPhysicsScene(scene* scn) {
	// work on physics scene
	if(!scn) return;
	physicsScene* phs = &scn->physics;

	// reset spatial index 
	resetSpatialIndex(&phs->index);

	// reset collision buffer
	resetCollisionEvents(&phs->collisions);
}

void freePhysicsScene(scene* scn) {
	// work on physics scene
	if(!scn) return;
	physicsScene* phs = &scn->physics;

	// free spatial index 
	freeSpatialIndex(&phs->index);

	// free collision buffer
	freeCollisionEvents(&phs->collisions);
}

void printPhysicsScene(scene* scn) {
	// work on physics scene
	if(!scn) return;
	physicsScene* phs = &scn->physics;

	// print spatial index 
	printSpatialIndex(&phs->index);
}
