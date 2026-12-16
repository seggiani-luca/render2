#ifndef PHYSICS_H
#define PHYSICS_H

#include "collision/collision.h"

// forward declaration of scene 
typedef struct scene scene;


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

// physics buffer size
#define PHYSICS_SIZE_STEP 1024

// -- views 

// an entity, which can be physically simulated
struct physicsEntity {
	// entity id
	uint32_t id;

	// entity transformation
	mat4 transform;

	// rigidbody of entity
	rigidBody* rigidbody;

	// collider of entity
	collider* collider;
	
	// struct for collision-specific data
	struct {
		// local collision bounds
		union {
			obb box;
			ellipsoid ellipsoid;
			meshCollider mesh;
		} local;

		// global collision bounds 
		aabb global;
	} collision;

	// struct for integration-specific data
	struct {

	} integral;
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
