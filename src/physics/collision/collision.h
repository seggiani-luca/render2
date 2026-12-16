#ifndef PHYSICS_COLLISION_H
#define PHYSICS_COLLISION_H

#include "../../spatial/spatial.h"
#include "../../data/mesh/mesh.h"
#include "../../math/math.h"

// -- results

// typedef of collision result
typedef struct {
	// point of collision
	float3 point;

	// normal of collision
    float3 normal;

	// penetration amount of collision
	float penetration;
} collisionHit;

// typedef of raycast result
typedef struct {

} rayHit;

// -- buffer

// forward declaration for physics events
typedef struct physicsEntity physicsEntity;

// collision event
struct collisionEvent {
	// first entity involved 
	physicsEntity* a;
	
	// second entity involved 
	physicsEntity* b;

	// collision info
	collisionHit hit;
};
typedef struct collisionEvent collisionEvent;

// buffer of collision events
struct collisionEventBuffer {
	// buffer of collision events
	collisionEvent* buf;

	// top of the event stack 
	size_t top; 

	// high water mark 
	size_t capacity;
};
typedef struct collisionEventBuffer collisionEventBuffer;

// add collision event to buffer
int addCollisionEvent(
	collisionEventBuffer* buf,
	physicsEntity* a,
	physicsEntity* b,
	collisionHit hit
);

// poll collision event from buffer
collisionEvent* pollCollisionEvent(collisionEventBuffer* buf);

// reset collision event buffer 
void resetCollisionEvents(collisionEventBuffer* buf);

// free collision event buffer 
void freeCollisionEvents(collisionEventBuffer* buf);


// -- primitives

// typedef of OBB box
typedef struct {
	float3 center;
	float3 extent;
	mat3 transform;
} obb;

// typedef of ellipsoid 
typedef struct {
	float3 center;
	float3 radii;
	mat3 transform;
} ellipsoid;

// typedef of mesh collider
typedef struct {
	meshSubmesh* submesh;
	mat4 transform;
} meshCollider;

// -- collision

// collision (1, 1) between OBB and OBB
int collideBoxBox(void* av, void* bv, collisionHit* result);

// collision (1, 2) between OBB and ellipsoid 
int collideBoxEllipsoid(void* av, void* bv, collisionHit* result);

// collision (1, 3) between OBB and mesh 
int collideBoxMesh(void* av, void* bv, collisionHit* result);

// collision (2, 2) between ellipsoid and ellipsoid 
int collideEllipsoidEllipsoid(void* av, void* bv, collisionHit* result);

// collision (2, 3) between ellipsoid and mesh 
int collideEllipsoidMesh(void* av, void* bv, collisionHit* result);

// collision (3, 3) between mesh and mesh 
int collideMeshMesh(void* av, void* bv, collisionHit* result);

//              |  BOX      ELLIPSOID  MESH
// -------------+-------------------------------
// BOX          |  OBB-OBB  OBB-Ell.   OBB-Mesh
// ELLIPSOID    |  /        Ell.-Ell.  Ell.-Mesh
// MESH         |  /        /          Mesh-Mesh

// typedef for collision function
typedef int (*collisionFunc)(void* a, void* b, collisionHit* hit);

// the actual collision function matrix. quite neat!
extern collisionFunc collisionMatrix[3][3];

// -- raycast

// raycast on OBB
int raycastBox(ray* r, obb* box, rayHit* hit);

// raycast on ellipsoid
int raycastEllipsoid(ray* r, ellipsoid* ellipsoid, rayHit* hit);

// raycast on mesh 
int raycastMesh(ray* r, meshCollider* mesh, rayHit* hit);

// -- scene

// finds active collisions of a physical entity, filling a buffer
void doEntityCollision(
    spatialIndex* index,
    collisionEventBuffer* buf,
    physicsEntity* ent
);

// precomputes collision data of a physical entity 
void precomputeEntityCollision(physicsEntity* pent, meshSubmesh* sm);

#endif
