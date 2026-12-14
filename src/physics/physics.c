#include "physics.h"
#include "../scene/scene.h"

// -- simulation 

void physics(scene* scn) {
	if(!scn) return;

	// TODO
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

	// check rigid body and collider
    if(!rbF || !colF) return NULL;

	// check mesh
    mesh* msh = meshF && meshF->ref ? meshF->ref->data : NULL;
    if(!msh) return NULL;
	
	// get submesh
    meshSubmesh* sm = getMeshSubmesh(msh, meshF->submesh);
    if(!sm) return NULL;

	// create entity
    physicsEntity* pent = xmalloc(sizeof(physicsEntity));
    pent->transform = transform;
	pent->rb = &rbF->val;
	pent->col = &colF->val;
	pent->sm = sm;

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

	// get mesh bounds
	aabb meshBounds = pent->sm->bounds;

	// add collider skin
	float skin = pent->col->skin;
	meshBounds.lower = vecSub3(meshBounds.lower,
		(float3){ skin, skin, skin }
	);
	meshBounds.upper = vecAdd3(meshBounds.upper,
		(float3){ skin, skin, skin }
	);

	// convert to world bounds
	aabb worldBounds = aabbToWorld(meshBounds, pent->transform);

	return worldBounds; 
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

	// reset spatia index 
	resetSpatialIndex(&phs->index);
}

void freePhysicsScene(scene* scn) {
	// work on physics scene
	if(!scn) return;
	physicsScene* phs = &scn->physics;

	// free spatial index 
	freeSpatialIndex(&phs->index);
}

void printPhysicsScene(scene* scn) {
	// work on physics scene
	if(!scn) return;
	physicsScene* phs = &scn->physics;

	// print spatial index 
	printSpatialIndex(&phs->index);
}
