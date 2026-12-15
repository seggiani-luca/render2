#ifndef PHYSICS_H
#define PHYSICS_H

#include "../math/math.h"
#include "../spatial/spatial.h"
#include "../data/mesh/mesh.h"

// forward declaration of scene 
typedef struct scene scene;

// -- primitives

// typedef of OBB box
typedef struct {
	aabb bounds;
	mat4 transform;
} obb;

// typedef of ellipsoid 
typedef struct {
	float3 radii;
	mat4 transform;
} ellipsoid;

// typedef of mesh collider
typedef struct {
	meshSubmesh* submesh;
	mat4 transform;
} meshCollider;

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

// -- constants

// physics transform name
#define PHS_TRANSFORM_NAME "Transform"

// physics mesh name
#define PHS_MESH_NAME "Mesh"

// physics rigid body name
#define PHS_RIGID_BODY_NAME "Rigid Body"

// physics collider name
#define PHS_COLLIDER_NAME "Collider"

// -- simulation

// simulates physics on a scene
void physics(scene* scn);

// -- objects

// definition of rigid body
struct rigidBody {
	// mass of body
	float mass;
};
typedef struct rigidBody rigidBody;

// types of colliders
typedef enum {
	COLLIDER_BOX       = 0,
	COLLIDER_ELLIPSOID = 1,
	COLLIDER_MESH      = 2,
	COLLIDER_SHAPES
} colliderShape;

// definition of collider
struct collider {
	// skin thickness of collider
	float skin;

	// shape of collider
	colliderShape shape;
};
typedef struct collider collider;

// forward declaration for physics events
typedef struct physicsEntity physicsEntity;

// physics buffer size
#define PHYSICS_SIZE_STEP 1024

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

// -- views 

// an entity, which can be physically simulated
struct physicsEntity {
	// entity id
	uint32_t id;

	// entity transformation
	mat4 transform;

	// rigidbody of entity
	rigidBody* rb;

	// collider of entity
	collider* col;

	// collision data based on shape
	union {
		obb box;
		ellipsoid ellipsoid;
		meshCollider mesh;
	} collision;

	// collision bounds
	aabb bounds;
};

// a physics view of a scene
typedef struct {
	// physics spatial index
	spatialIndex index;

	// collision buffer
	collisionEventBuffer collisions;
} physicsScene;

// creates physics view of a scene
void newPhysicsScene(scene* scn);

// updates physics view of a scene
void updatePhysicsScene(scene* scn);

// resets physics view of a scene
void resetPhysicsScene(scene* scn);

// frees physics view of a scene
void freePhysicsScene(scene* scn);

// prints physics view of a scene
void printPhysicsScene(scene* scn);

#endif
