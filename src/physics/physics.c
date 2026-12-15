#include "physics.h"
#include "../scene/scene.h"

// -- collision

// the collision matrix for the given collider shapes is:
//
//              |  BOX      ELLIPSOID  MESH
// -------------+-------------------------------
// BOX          |  OBB-OBB  OBB-Ell.   OBB-Mesh
// ELLIPSOID    |  /        Ell.-Ell.  Ell.-Mesh
// MESH         |  /        /          Mesh-Mesh
//
// plus on raycast check function per shape

int collideBoxBox(
    const obb* a,
    const obb* b,
    collisionHit* result
) {

}

int collideBoxEllipsoid(
    const obb* a,
    const ellipsoid* b,
    collisionHit* result
) {

}

int collideBoxMesh(
    const obb* a,
    const meshSubmesh* b,
    const mat4* transformB,
    collisionHit* result
) {

}

int collideEllipsoidEllipsoid(
    const ellipsoid* a,
    const ellipsoid* b,
    collisionHit* result
) {

}

int collideEllipsoidMesh(
    const ellipsoid* a,
    const meshSubmesh* b,
    const mat4* transformB,
    collisionHit* result
) {

}

int collideMeshMesh(
    const meshSubmesh* a,
    const mat4* transformA,
    const meshSubmesh* b,
    const mat4* transformB,
    collisionHit* result
) {

}

// -- raycast

int raycastBox(
    const ray* r,
    const obb* box,
    rayHit* hit
) {

}

int raycastEllipsoid(
    const ray* r,
    const ellipsoid* ellipsoid,
    rayHit* hit
) {

}

int raycastMesh(
    const ray* r,
    const meshSubmesh* mesh,
    const mat4* transform,
    rayHit* hit
) {

}

// -- integration 

void physics(scene* scn) {
	if(!scn) return;

	// TODO
}

// -- spatial index

// helper to compute collision data from physics entity
void getPhysicsCollision(physicsEntity* pent, meshSubmesh* sm) {
	// get mesh bounds
	aabb meshBounds = sm->bounds;

	// add collider skin
	float skin = pent->col->skin;
	meshBounds.lower = vecSub3(meshBounds.lower,
		(float3){ skin, skin, skin }
	);
	meshBounds.upper = vecAdd3(meshBounds.upper,
		(float3){ skin, skin, skin }
	);

	// distinguish collider types
	switch(pent->col->shape) {
		case COLLIDER_BOX: {
			// the OBB centered on the entity
			pent->collision.box.bounds = meshBounds;
			pent->collision.box.transform = pent->transform;
		} break;
		case COLLIDER_ELLIPSOID: {
			// get center / extent representation
			float3 center = aabbCenter(meshBounds);
			float3 extent = aabbExtent(meshBounds);

			// transform origin
			mat4 transform = matMul4(translationToMat4(center), pent->transform);

			// the ellipsoid centered on the entity
			pent->collision.ellipsoid.radii = extent;
			pent->collision.ellipsoid.transform = transform;
		} break;
		case COLLIDER_MESH: {
			// simply, the mesh itself
			pent->collision.mesh = sm;
		} break;
		default: break;
	}
}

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
    pent->transform = transform;
	pent->rb = rbF ? &rbF->val : NULL;
	pent->col = &colF->val;

	// create collider
	getPhysicsCollision(pent, sm);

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

	switch(pent->col->shape) {
		case COLLIDER_BOX: {
			// the OBB centered on the entity
			return aabbToWorld(
				pent->collision.box.bounds,
				pent->collision.box.transform
			);
		} break;
		case COLLIDER_ELLIPSOID: {
			// get bounds back
			aabb bounds = (aabb){
				.lower = vecNeg3(pent->collision.ellipsoid.radii),
				.upper = pent->collision.ellipsoid.radii
			};

			// the ellipsoid centered on the entity
			return aabbToWorld(
				bounds,
				pent->collision.ellipsoid.transform
			);
		} break;
		case COLLIDER_MESH: {
			// simply, the mesh itself
			aabb meshBounds = pent->collision.mesh->bounds;

			// add collider skin
			float skin = pent->col->skin;
			meshBounds.lower = vecSub3(meshBounds.lower,
				(float3){ skin, skin, skin }
			);
			meshBounds.upper = vecAdd3(meshBounds.upper,
				(float3){ skin, skin, skin }
			);

			// convert to world bounds
			return aabbToWorld(meshBounds, pent->transform);
		} break;
		default: break;
	}

	return emptyBounds; 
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
